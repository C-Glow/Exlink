#pragma once
#include <cstddef>
#include <cstdint>

#include "app/app.h"
#include "domain/ota_boot_guard.h"
#include "domain/ota_protocol.h"
#include "domain/spsc_ring.h"

/**
 * @brief BLE OTA 服务：启动确认/回退、协议状态机、ring 流控与通知重试。
 *
 * BLE 回调只把写帧封装后入 ring；Flash、NVS、状态迁移与通知全部在主循环 tick 内完成。
 */
namespace services {

class Ota : public BackgroundService {
public:
    Ota() = default;
    void begin() override;
    void tick(uint32_t now_ms) override;

    /// @name 界面命令（主循环/UI 任务调用）
    /// @{
    /** @brief 从 Idle/Error 进入 Ready，开始 120s 武装窗口；试用确认期间拒绝。 */
    bool arm();
    /** @brief 页面取消/离开：Ready/Receiving 中止并回 Idle；Done 中忽略。 */
    void cancel();
    /// @}

    /// @name 界面查询
    /// @{
    domain::ota::State state() const { return state_; }
    domain::ota::Error last_error() const { return lastError_; }
    uint32_t received() const { return received_; }
    uint32_t total() const { return total_; }
    bool trial_active() const { return trialActive_; }
    domain::ota::BootGuardAction boot_action() const { return bootAction_; }
    /// @}

private:
    static void rx_trampoline(uint8_t kind, const uint8_t* data, size_t len);
    void on_rx(uint8_t kind, const uint8_t* data, size_t len);

    void handle_record(uint8_t kind, const uint8_t* data, uint16_t len, uint32_t now_ms);
    void handle_control(const uint8_t* data, uint16_t len, uint32_t now_ms);
    void handle_data(const uint8_t* data, uint16_t len, uint32_t now_ms);
    void handle_start(uint32_t total_size, uint32_t now_ms);
    void handle_end(uint32_t now_ms);
    void fail(domain::ota::Error code, uint32_t now_ms, bool notify = true);
    void reset_to_idle();

    void queue_notify(domain::ota::Notify type, domain::ota::Error code,
                      const uint8_t* payload, uint16_t payloadLen, uint32_t now_ms);
    void queue_status(uint32_t now_ms, uint16_t probeLen = 0);
    void maybe_resend_ack(uint32_t now_ms);
    void queue_error(domain::ota::Error code, uint32_t now_ms);
    void pump_notify(uint32_t now_ms);
    void boot_guard_begin();
    void confirm_tick(uint32_t now_ms);

    // 存储先于 ring 声明，保证构造时存储已就绪。
    uint8_t ringBuf_[domain::ota::kRingBytes] = {};
    domain::SpscRing ring_{ringBuf_, domain::ota::kRingBytes};
    uint8_t payloadBuf_[domain::ota::kMaxFrameBytes] = {};
    uint8_t pending_[4 + 12] = {};
    uint16_t pendingLen_ = 0;
    uint8_t pendingPrio_ = 0;
    uint8_t notifyAttempts_ = 0;
    uint32_t nextNotifyMs_ = 0;

    volatile domain::ota::State state_ = domain::ota::State::kIdle;
    volatile bool overflow_ = false;
    domain::ota::Error lastError_ = domain::ota::Error::kOk;
    uint32_t received_ = 0;
    uint32_t total_ = 0;
    uint32_t lastAck_ = 0;
    uint32_t nowMs_ = 0;
    uint32_t armDeadlineMs_ = 0;
    uint32_t lastProgressMs_ = 0;
    uint32_t sessionGen_ = 0;
    uint32_t rebootAtMs_ = 0;
    bool rebootRequested_ = false;
    uint8_t lastAckPayload_[4] = {};
    uint8_t ackResendLeft_ = 0;
    uint32_t ackResendNextMs_ = 0;

    bool trialActive_ = false;
    bool trialStartSet_ = false;
    bool rollbackHeld_ = false;
    uint32_t trialStartMs_ = 0;
    uint32_t nextConfirmMs_ = 0;
    domain::ota::BootGuardAction bootAction_ = domain::ota::BootGuardAction::kNone;
};

/** @brief 返回 OTA 服务单例。 */
Ota& ota();

} // namespace services
