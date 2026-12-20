#include "services/ota.h"

#include "drivers/ble_link.h"
#include "drivers/ota_flash.h"
#include "hal/log.h"

namespace services {
namespace {

using domain::ota::BootGuardAction;
using domain::ota::Command;
using domain::ota::Error;
using domain::ota::Notify;
using domain::ota::State;

bool reached(uint32_t now_ms, uint32_t deadline_ms) {
    return (int32_t)(now_ms - deadline_ms) >= 0;
}

Error map_flash_error(drivers::ota_flash::Error e) {
    switch (e) {
        case drivers::ota_flash::Error::kBadSize: return Error::kTooLarge;
        case drivers::ota_flash::Error::kBegin: return Error::kFlashBegin;
        case drivers::ota_flash::Error::kWrite: return Error::kFlashWrite;
        case drivers::ota_flash::Error::kFinish: return Error::kFlashFinish;
        case drivers::ota_flash::Error::kVerify: return Error::kVerify;
        case drivers::ota_flash::Error::kNvs: return Error::kNvs;
        case drivers::ota_flash::Error::kSetBoot: return Error::kSetBoot;
        case drivers::ota_flash::Error::kOk:
        default: return Error::kInternal;
    }
}

} // namespace

Ota& ota() {
    static Ota instance;
    return instance;
}

void Ota::begin() {
    boot_guard_begin();
    drivers::ble_link::set_ota_rx_sink(&Ota::rx_trampoline);
    hal::log::info("OTA", "service ready");
}

void Ota::boot_guard_begin() {
    bootAction_ = BootGuardAction::kNone;
    domain::ota::OtaBootRecord rec = {};
    const bool hasRecord = drivers::ota_flash::load_boot_record(&rec);
    const uint8_t running = drivers::ota_flash::running_slot();
    const domain::ota::BootGuardResult result =
        domain::ota::ota_boot_guard_evaluate(rec, running, domain::ota::kMaxTrialBoots);
    bootAction_ = hasRecord ? result.action : BootGuardAction::kClearRecord;
    if (!hasRecord) {
        // Preferences 无键时 load 返回 false，此时无需真正清除。
        bootAction_ = (result.action == BootGuardAction::kClearRecord) ? BootGuardAction::kNone
                                                                       : result.action;
    }
    switch (result.action) {
        case BootGuardAction::kPersistTrial:
            trialActive_ = true;
            trialStartSet_ = false;
            if (!drivers::ota_flash::save_boot_record(result.record)) {
                hal::log::error("OTA", "trial record save failed");
            }
            break;
        case BootGuardAction::kRollback:
            if (!drivers::ota_flash::set_boot_partition(result.record.fallbackSlot)) {
                hal::log::error("OTA", "rollback boot set failed");
                rollbackHeld_ = true;
                break;
            }
            (void)drivers::ota_flash::clear_boot_record();
            hal::log::error("OTA", "trial exceeded rollback");
            rollbackHeld_ = true;
            drivers::ota_flash::restart();
            break;
        case BootGuardAction::kClearRecord:
            if (hasRecord) (void)drivers::ota_flash::clear_boot_record();
            break;
        case BootGuardAction::kNone:
        default:
            break;
    }
}

void Ota::confirm_tick(uint32_t now_ms) {
    if (!trialActive_) return;
    if (!trialStartSet_) {
        trialStartSet_ = true;
        trialStartMs_ = now_ms;
        nextConfirmMs_ = now_ms + domain::ota::kConfirmDelayMs;
        return;
    }
    if (!reached(now_ms, nextConfirmMs_)) return;
    // 先清除待确认记录，再告知系统镜像已稳定；清除失败则保留试用状态并稍后重试。
    if (!drivers::ota_flash::clear_boot_record()) {
        nextConfirmMs_ = now_ms + 1000;
        return;
    }
    drivers::ota_flash::mark_running_valid();
    trialActive_ = false;
    bootAction_ = BootGuardAction::kNone;
}

void Ota::rx_trampoline(uint8_t kind, const uint8_t* data, size_t len) {
    ota().on_rx(kind, data, len);
}

void Ota::on_rx(uint8_t kind, const uint8_t* data, size_t len) {
    if (!data || len == 0 || len > domain::ota::kMaxFrameBytes) return;
    if (kind == drivers::ble_link::kOtaKindData &&
        state_ != State::kReceiving) {
        return;
    }
    if (kind != drivers::ble_link::kOtaKindData && kind != drivers::ble_link::kOtaKindControl) {
        return;
    }
    uint8_t rec[3 + domain::ota::kMaxFrameBytes];
    rec[0] = kind;
    domain::ota::write_u16(rec + 1, (uint16_t)len);
    const uint16_t n = (uint16_t)len;
    for (uint16_t i = 0; i < n; i++) rec[3 + i] = data[i];
    if (!ring_.push(rec, 3 + (uint32_t)n)) overflow_ = true;
}

bool Ota::arm() {
    // 试用确认或回滚期间不允许重新武装，避免覆盖启动记录。
    if (trialActive_ || rollbackHeld_) return false;
    if (state_ == State::kReady || state_ == State::kReceiving || state_ == State::kDone) return false;
    ring_.clear();
    overflow_ = false;
    pendingLen_ = 0;
    pendingPrio_ = 0;
    notifyAttempts_ = 0;
    received_ = 0;
    total_ = 0;
    lastAck_ = 0;
    lastError_ = Error::kOk;
    rebootRequested_ = false;
    armDeadlineMs_ = nowMs_ + domain::ota::kArmTimeoutMs;
    state_ = State::kReady;
    ackResendLeft_ = 0;
    return true;
}

void Ota::cancel() {
    if (state_ == State::kDone || rollbackHeld_) return;
    if (state_ == State::kReceiving) drivers::ota_flash::abort();
    reset_to_idle();
}

void Ota::reset_to_idle() {
    state_ = State::kIdle;
    ring_.clear();
    overflow_ = false;
    pendingLen_ = 0;
    pendingPrio_ = 0;
    notifyAttempts_ = 0;
    received_ = 0;
    total_ = 0;
    lastAck_ = 0;
    lastError_ = Error::kOk;
    armDeadlineMs_ = 0;
    rebootRequested_ = false;
    ackResendLeft_ = 0;
}

void Ota::fail(Error code, uint32_t now_ms, bool notify) {
    const bool was_receiving = (state_ == State::kReceiving);
    state_ = State::kError;
    if (was_receiving) drivers::ota_flash::abort();
    ring_.clear();
    overflow_ = false;
    lastError_ = code;
    pendingLen_ = 0;
    pendingPrio_ = 0;
    notifyAttempts_ = 0;
    ackResendLeft_ = 0;
    if (notify) queue_error(code, now_ms);
    (void)was_receiving;
}

void Ota::tick(uint32_t now_ms) {
    nowMs_ = now_ms;
    confirm_tick(now_ms);
    if (rollbackHeld_) return;

    if (overflow_) {
        if (state_ == State::kReceiving) {
            fail(Error::kOverflow, now_ms);
        } else {
            overflow_ = false;
        }
    }

    if (state_ == State::kReady && reached(now_ms, armDeadlineMs_)) {
        reset_to_idle();
    }
    if (state_ == State::kReceiving) {
        if (drivers::ble_link::connection_generation() != sessionGen_) {
            fail(Error::kTimeout, now_ms, false);
        } else if ((uint32_t)(now_ms - lastProgressMs_) >= domain::ota::kSessionTimeoutMs) {
            fail(Error::kTimeout, now_ms);
        }
    }

    // 每帧最多处理 32 条记录，防止上传期间长时间阻塞 LVGL。
    for (int processed = 0; processed < 32; processed++) {
        if (state_ != State::kReady && state_ != State::kReceiving && state_ != State::kError &&
            state_ != State::kDone && state_ != State::kIdle) {
            break;
        }
        uint8_t hdr[3] = {};
        if (ring_.pop(hdr, 3) != 3) break;
        const uint8_t kind = hdr[0];
        const uint16_t len = domain::ota::read_u16(hdr + 1);
        if (kind != drivers::ble_link::kOtaKindControl &&
            kind != drivers::ble_link::kOtaKindData) {
            break;
        }
        if (len == 0 || len > domain::ota::kMaxFrameBytes) {
            // 记录头损坏后 ring 无法再对齐，丢弃剩余数据并中止会话。
            if (state_ == State::kReceiving) {
                fail(Error::kOverflow, now_ms);
            } else {
                ring_.clear();
            }
            break;
        }
        if (ring_.pop(payloadBuf_, len) != len) break;
        handle_record(kind, payloadBuf_, len, now_ms);
    }

    pump_notify(now_ms);
    maybe_resend_ack(now_ms);

    if (state_ == State::kDone && !rebootRequested_ && reached(now_ms, rebootAtMs_)) {
        rebootRequested_ = true;
        drivers::ota_flash::restart();
    }
}

void Ota::handle_record(uint8_t kind, const uint8_t* data, uint16_t len, uint32_t now_ms) {
    if (kind == drivers::ble_link::kOtaKindControl) {
        handle_control(data, len, now_ms);
    } else if (kind == drivers::ble_link::kOtaKindData) {
        handle_data(data, len, now_ms);
    }
}

void Ota::handle_control(const uint8_t* data, uint16_t len, uint32_t now_ms) {
    domain::ota::ControlView view = {};
    if (!domain::ota::parse_control(data, len, &view)) {
        // 畸形控制帧只回报错误，不改变当前状态、不刷新会话超时。
        queue_error(Error::kBadFrame, now_ms);
        return;
    }
    const State st = state_;
    const Command cmd = view.cmd;

    if (cmd == Command::kGetStatus) {
        if (view.payloadLen != 0) {
            queue_error(Error::kBadFrame, now_ms);
            return;
        }
        queue_status(now_ms);
        return;
    }
    if (cmd == Command::kProbe) {
        // PROBE 的负载就是填充字节，响应回显实际收到的整帧长度，网页据此拒绝被截断的写入。
        if (st == State::kReceiving) lastProgressMs_ = now_ms;
        queue_status(now_ms, (uint16_t)len);
        return;
    }
    if (st == State::kDone) {
        queue_error(Error::kBadState, now_ms);
        return;
    }
    if (cmd == Command::kAbort) {
        if (st == State::kIdle) {
            queue_status(now_ms);
        } else if (st == State::kReceiving) {
            drivers::ota_flash::abort();
            reset_to_idle();
            queue_status(now_ms);
        } else {
            reset_to_idle();
            queue_status(now_ms);
        }
        return;
    }
    if (st == State::kIdle) {
        queue_error(Error::kNotArmed, now_ms);
        return;
    }
    if (cmd == Command::kGetInfo) {
        if (view.payloadLen != 0) {
            queue_error(Error::kBadFrame, now_ms);
            return;
        }
        if (st == State::kReady || st == State::kReceiving) {
            if (st == State::kReceiving) lastProgressMs_ = now_ms;
            domain::ota::ImageInfo info = {};
            info.totalSize = total_;
            info.runningSlot = drivers::ota_flash::running_slot();
            info.maxChunk = domain::ota::kMaxChunk;
            info.windowBytes = domain::ota::kWindowBytes;
            info.maxImageSize = drivers::ota_flash::slot_capacity();
            uint8_t payload[10] = {};
            const uint16_t n = domain::ota::encode_info(payload, sizeof(payload), info);
            queue_notify(Notify::kInfo, Error::kOk, payload, n, now_ms);
        } else {
            queue_error(st == State::kError ? Error::kBadState : Error::kNotArmed, now_ms);
        }
        return;
    }
    if (cmd == Command::kStart) {
        if (st != State::kReady) {
            queue_error(Error::kBadState, now_ms);
            return;
        }
        if (view.payloadLen != 4) {
            queue_error(Error::kBadFrame, now_ms);
            return;
        }
        handle_start(domain::ota::read_u32(view.payload), now_ms);
        return;
    }
    if (cmd == Command::kEnd) {
        if (st != State::kReceiving) {
            queue_error(Error::kBadState, now_ms);
            return;
        }
        if (view.payloadLen != 0) {
            queue_error(Error::kBadFrame, now_ms);
            return;
        }
        lastProgressMs_ = now_ms;
        handle_end(now_ms);
        return;
    }
    queue_error(Error::kBadFrame, now_ms);
}

void Ota::handle_start(uint32_t total_size, uint32_t now_ms) {
    const uint32_t cap = drivers::ota_flash::slot_capacity();
    if (total_size == 0 || total_size > cap) {
        lastError_ = Error::kTooLarge;
        queue_error(Error::kTooLarge, now_ms);
        return;
    }
    if (!drivers::ota_flash::begin(total_size)) {
        const Error e = map_flash_error(drivers::ota_flash::last_error());
        lastError_ = e;
        queue_error(e, now_ms);
        return;
    }
    total_ = total_size;
    received_ = 0;
    lastAck_ = 0;
    lastProgressMs_ = now_ms;
    sessionGen_ = drivers::ble_link::connection_generation();
    lastError_ = Error::kOk;
    rebootRequested_ = false;
    ackResendLeft_ = 0;
    state_ = State::kReceiving;
    uint8_t payload[4] = {};
    const uint16_t n = domain::ota::encode_ack(payload, sizeof(payload), 0);
    queue_notify(Notify::kAck, Error::kOk, payload, n, now_ms);
}

void Ota::handle_data(const uint8_t* data, uint16_t len, uint32_t now_ms) {
    if (state_ != State::kReceiving) return;
    domain::ota::DataView view = {};
    if (!domain::ota::parse_data(data, len, &view)) {
        queue_error(Error::kBadFrame, now_ms);
        return;
    }
    if (view.offset != received_) {
        fail(Error::kOffset, now_ms);
        return;
    }
    if ((uint32_t)view.len > total_ - received_) {
        fail(Error::kSizeMismatch, now_ms);
        return;
    }
    if (!drivers::ota_flash::write(view.data, view.len)) {
        fail(map_flash_error(drivers::ota_flash::last_error()), now_ms);
        return;
    }
    received_ += view.len;
    lastProgressMs_ = now_ms;
    if (received_ == total_ ||
        (uint32_t)(received_ - lastAck_) >= domain::ota::kAckThresholdBytes) {
        lastAck_ = received_;
        uint8_t payload[4] = {};
        const uint16_t n = domain::ota::encode_ack(payload, sizeof(payload), received_);
        queue_notify(Notify::kAck, Error::kOk, payload, n, now_ms);
        if (n == 4) {
            for (uint8_t i = 0; i < 4; i++) lastAckPayload_[i] = payload[i];
            ackResendLeft_ = 6;
            ackResendNextMs_ = now_ms + 200;
        }
    }
}

void Ota::handle_end(uint32_t now_ms) {
    if (received_ != total_) {
        fail(Error::kSizeMismatch, now_ms);
        return;
    }
    domain::ota::ImageInfo info = {};
    if (!drivers::ota_flash::finish(&info)) {
        fail(map_flash_error(drivers::ota_flash::last_error()), now_ms);
        return;
    }
    const uint8_t running = drivers::ota_flash::running_slot();
    const uint8_t inactive = drivers::ota_flash::inactive_slot();
    domain::ota::OtaBootRecord rec = {};
    rec.magic = domain::ota::kBootRecordMagic;
    rec.version = domain::ota::kBootRecordVersion;
    rec.phase = domain::ota::kBootPhaseTrial;
    rec.candidateSlot = inactive;
    rec.attempts = 0;
    rec.fallbackSlot = running;
    if (!drivers::ota_flash::save_boot_record(rec)) {
        fail(Error::kNvs, now_ms);
        return;
    }
    if (!drivers::ota_flash::set_boot_partition(inactive)) {
        (void)drivers::ota_flash::clear_boot_record();
        fail(Error::kSetBoot, now_ms);
        return;
    }
    lastError_ = Error::kOk;
    state_ = State::kDone;
    ackResendLeft_ = 0;
    rebootAtMs_ = now_ms + domain::ota::kRebootDelayMs;
    rebootRequested_ = false;
    uint8_t payload[4] = {};
    const uint16_t n = domain::ota::encode_done(payload, sizeof(payload), received_);
    queue_notify(Notify::kDone, Error::kOk, payload, n, now_ms);
}

void Ota::queue_notify(Notify type, Error code, const uint8_t* payload, uint16_t payloadLen,
                       uint32_t now_ms) {
    if (!payload && payloadLen > 0) return;
    if (payloadLen > 12) return;
    const uint8_t prio = (type == Notify::kInfo || type == Notify::kAck)
                             ? 1
                             : (type == Notify::kStatus ? 2 : 3);
    // 低优先级帧不能覆盖尚未发出的 ERROR/DONE/STATUS。
    if (pendingLen_ != 0 && prio < pendingPrio_) return;
    pending_[0] = domain::ota::kFrameMagic;
    pending_[1] = (uint8_t)type;
    pending_[2] = (uint8_t)code;
    pending_[3] = (uint8_t)payloadLen;
    for (uint16_t i = 0; i < payloadLen; i++) pending_[4 + i] = payload[i];
    pendingLen_ = (uint16_t)(4 + payloadLen);
    pendingPrio_ = prio;
    notifyAttempts_ = 0;
    nextNotifyMs_ = now_ms;
}

void Ota::queue_status(uint32_t now_ms, uint16_t probeLen) {
    uint8_t payload[12] = {};
    const uint16_t n = probeLen
                           ? domain::ota::encode_probe_status(payload, sizeof(payload), state_,
                                                              lastError_, received_, total_, probeLen)
                           : domain::ota::encode_status(payload, sizeof(payload), state_, lastError_,
                                                        received_, total_);
    queue_notify(Notify::kStatus, Error::kOk, payload, n, now_ms);
}

void Ota::queue_error(Error code, uint32_t now_ms) {
    uint8_t payload[4] = {};
    const uint16_t n = domain::ota::encode_error(payload, sizeof(payload), received_);
    queue_notify(Notify::kError, code, payload, n, now_ms);
}

void Ota::pump_notify(uint32_t now_ms) {
    if (pendingLen_ == 0) return;
    if (!reached(now_ms, nextNotifyMs_)) return;
    if (drivers::ble_link::ota_notify(pending_, pendingLen_)) {
        // Arduino BLE 的 notify() 无返回值；DONE/终态 ERROR 多播几次以降低单帧丢失概率。
        const bool terminal = pendingPrio_ >= 3 &&
                              (state_ == State::kDone || state_ == State::kError);
        if (terminal && ++notifyAttempts_ < 10) {
            nextNotifyMs_ = now_ms + 200;
            return;
        }
        pendingLen_ = 0;
        pendingPrio_ = 0;
        notifyAttempts_ = 0;
        return;
    }
    notifyAttempts_++;
    if (notifyAttempts_ >= 10) {
        // best-effort：最多重试约 500ms，避免通知一直占住发送槽。
        pendingLen_ = 0;
        pendingPrio_ = 0;
        notifyAttempts_ = 0;
        return;
    }
    nextNotifyMs_ = now_ms + 50;
}

void Ota::maybe_resend_ack(uint32_t now_ms) {
    if (state_ != State::kReceiving || pendingLen_ != 0 || ackResendLeft_ == 0) return;
    if (!reached(now_ms, ackResendNextMs_)) return;
    uint8_t frame[8] = {domain::ota::kFrameMagic, (uint8_t)Notify::kAck, 0, 4, 0, 0, 0, 0};
    for (uint8_t i = 0; i < 4; i++) frame[4 + i] = lastAckPayload_[i];
    // 同样无法感知送达，固定重发最近一次 ACK 若干次；重复 ACK 对网页幂等。
    (void)drivers::ble_link::ota_notify(frame, sizeof(frame));
    ackResendLeft_--;
    ackResendNextMs_ = now_ms + 200;
}

} // namespace services
