#include "sim_ota_test.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "BLEDevice.h"
#include "esp_ota_ops.h"
#include "services/ota.h"
#include "sim_hw.h"

namespace sim_ota_test {
namespace {

constexpr const char* kControlUuid = "7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f01";
constexpr const char* kDataUuid    = "7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f02";
constexpr const char* kStatusUuid  = "7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f03";

using domain::ota::State;

enum class Stage {
    kProbe,
    kProbeWait,
    kWaitReady,
    kGetInfo,
    kInfoWait,
    kStart,
    kStartWait,
    kData,
    kFinalAckWait,
    kEnd,
    kDoneWait,
    kRebootWait,
    kPass,
    kFail,
};

Stage       g_stage = Stage::kProbe;
int         g_startFrame = 0;
uint32_t    g_total = 0;
uint32_t    g_nextOffset = 0;
uint32_t    g_acked = 0;
uint32_t    g_probeNotifyBaseline = 0;
bool        g_centralConnected = false;
std::vector<uint8_t> g_image;

BLEDevice*          g_dummy = nullptr;  // 占位，避免未使用告警
BLECharacteristic* controlChar() { return BLEDevice::simServer()->simFindCharacteristic(kControlUuid); }
BLECharacteristic* dataChar() { return BLEDevice::simServer()->simFindCharacteristic(kDataUuid); }
BLECharacteristic* statusChar() { return BLEDevice::simServer()->simFindCharacteristic(kStatusUuid); }

void fail(const std::string& why) {
    if (g_stage == Stage::kFail || g_stage == Stage::kPass) return;
    g_stage = Stage::kFail;
    std::fprintf(stderr, "[ota_test] FAIL: %s\n", why.c_str());
}

bool readNotify(uint8_t* type, uint8_t* code, std::string* payload) {
    BLECharacteristic* st = statusChar();
    if (!st) return false;
    const std::string& v = st->simValue();
    if (v.size() < 4) return false;
    const uint8_t* b = (const uint8_t*)v.data();
    if (b[0] != 0x4F) return false;
    if (v.size() != (size_t)4 + b[3]) return false;
    if (type) *type = b[1];
    if (code) *code = b[2];
    if (payload) payload->assign((const char*)b + 4, b[3]);
    return true;
}

uint32_t le32(const std::string& s, size_t off) {
    if (off + 4 > s.size()) return 0;
    const uint8_t* p = (const uint8_t*)s.data() + off;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void build_data_frame(uint32_t offset, uint16_t len, std::string* out) {
    out->assign(6 + len, '\0');
    uint8_t* p = (uint8_t*)&(*out)[0];
    p[0] = (uint8_t)(offset);
    p[1] = (uint8_t)(offset >> 8);
    p[2] = (uint8_t)(offset >> 16);
    p[3] = (uint8_t)(offset >> 24);
    p[4] = (uint8_t)(len);
    p[5] = (uint8_t)(len >> 8);
    std::memcpy(p + 6, g_image.data() + offset, len);
}

void build_image() {
    g_total = 12305;
    g_image.assign(g_total, 0xAA);
    g_image[0] = 0xE9;
    // 至少容纳完整 esp_app_desc_t，供结束校验按真实结构读取。
    if (g_image.size() < 32 + sizeof(esp_app_desc_t)) g_image.resize(32 + sizeof(esp_app_desc_t), 0);
    esp_app_desc_t desc = {};
    desc.magic_word = 0xABCD5432u;
    std::strncpy(desc.version, "0.1.0-sim", sizeof(desc.version) - 1);
    std::strncpy(desc.project_name, "Exlink", sizeof(desc.project_name) - 1);
    std::memcpy(g_image.data() + 32, &desc, sizeof(desc));
}

} // namespace

void tick(int frame) {
    (void)g_dummy;
    if (g_stage == Stage::kPass || g_stage == Stage::kFail) return;
    if (g_startFrame == 0) g_startFrame = frame;
    BLECharacteristic* ctrl = controlChar();
    BLECharacteristic* data = dataChar();
    BLECharacteristic* status = statusChar();
    if (!ctrl || !data || !status) {
        fail("OTA GATT characteristics were not registered");
        return;
    }
    if (frame - g_startFrame > 2400) {
        fail("timeout in stage " + std::to_string((int)g_stage));
        return;
    }
    if (!g_centralConnected) {
        g_centralConnected = true;
        sim::ble_set_connected(true);
        BLEDevice::simServer()->simSetConnected(true);
        sim::log_line("[ota_test] simulator central connected");
    }

    uint8_t type = 0, code = 0;
    std::string payload;
    switch (g_stage) {
        case Stage::kProbe: {
            // Idle 状态下发 510 字节 PROBE：不得改变状态，应回 STATUS。
            std::string frame510(510, '\0');
            frame510[0] = 0x4F;
            frame510[1] = 0x06;
            g_probeNotifyBaseline = status->simNotifyCount();
            ctrl->simWrite(frame510);
            g_stage = Stage::kProbeWait;
            break;
        }
        case Stage::kProbeWait: {
            if (status->simNotifyCount() <= g_probeNotifyBaseline) break;
            if (!readNotify(&type, &code, &payload) || type != 0x85 || code != 0) {
                fail("PROBE did not answer STATUS(OK)");
                break;
            }
            if (payload.size() != 12 || (uint8_t)payload[0] != (uint8_t)State::kIdle ||
                (uint16_t)((uint8_t)payload[10] | ((uint16_t)(uint8_t)payload[11] << 8)) != 510) {
                fail("PROBE response missing state or echoed 510 length");
                break;
            }
            sim::log_line("[ota_test] PROBE 510B answered STATUS(Idle)+echo 510");
            g_stage = Stage::kWaitReady;
            break;
        }
        case Stage::kWaitReady: {
            if (services::ota().state() == State::kReady) {
                g_stage = Stage::kGetInfo;
            }
            break;
        }
        case Stage::kGetInfo: {
            const uint8_t cmd[2] = {0x4F, 0x01};
            ctrl->simWrite(cmd, sizeof(cmd));
            g_stage = Stage::kInfoWait;
            break;
        }
        case Stage::kInfoWait: {
            if (!readNotify(&type, &code, &payload)) break;
            if (type != 0x81 || code != 0 || payload.size() != 10) {
                fail("expected INFO");
                break;
            }
            const uint8_t* p = (const uint8_t*)payload.data();
            const uint16_t maxChunk = (uint16_t)(p[2] | (p[3] << 8));
            const uint16_t window = (uint16_t)(p[4] | (p[5] << 8));
            const uint32_t maxImage = le32(payload, 6);
            if (p[0] != 1 || p[1] != 0 || maxChunk != 504 || window != 8192 || maxImage != 0x700000) {
                fail("INFO capability mismatch");
                break;
            }
            build_image();
            if (g_total > maxImage) { fail("test image too large"); break; }
            sim::log_line("[ota_test] INFO ok: maxChunk=%u window=%u maxImage=%u",
                          (unsigned)maxChunk, (unsigned)window, (unsigned)maxImage);
            g_stage = Stage::kStart;
            break;
        }
        case Stage::kStart: {
            std::string f(6, '\0');
            f[0] = 0x4F;
            f[1] = 0x02;
            f[2] = (char)(g_total);
            f[3] = (char)(g_total >> 8);
            f[4] = (char)(g_total >> 16);
            f[5] = (char)(g_total >> 24);
            ctrl->simWrite(f);
            g_stage = Stage::kStartWait;
            break;
        }
        case Stage::kStartWait: {
            if (!readNotify(&type, &code, &payload)) break;
            if (type == 0x84) { fail("START returned ERROR code " + std::to_string(code)); break; }
            if (type != 0x82 || le32(payload, 0) != 0) { fail("expected ACK(0) after START"); break; }
            sim::log_line("[ota_test] START accepted, sending %u bytes", (unsigned)g_total);
            g_stage = Stage::kData;
            break;
        }
        case Stage::kData: {
            if (readNotify(&type, &code, &payload)) {
                if (type == 0x82) g_acked = le32(payload, 0);
                if (type == 0x84) { fail("device ERROR code " + std::to_string(code)); return; }
            }
            if (g_nextOffset >= g_total) {
                g_stage = Stage::kFinalAckWait;
                break;
            }
            // 每帧最多注入 4 片，避免一次塞满 ring；严格按窗口发送。
            for (int i = 0; i < 4 && g_nextOffset < g_total; i++) {
                if (g_nextOffset >= g_acked + 8192u) break;
                const uint16_t n = (uint16_t)((g_total - g_nextOffset > 504u) ? 504u : (g_total - g_nextOffset));
                std::string frame;
                build_data_frame(g_nextOffset, n, &frame);
                data->simWrite(frame);
                g_nextOffset += n;
            }
            break;
        }
        case Stage::kFinalAckWait: {
            if (readNotify(&type, &code, &payload)) {
                if (type == 0x82) g_acked = le32(payload, 0);
                if (type == 0x84) { fail("device ERROR code " + std::to_string(code)); return; }
            }
            if (g_acked < g_total) break;
            if (sim_ota::image_size() != g_total) {
                fail("flash image size mismatch: " + std::to_string(sim_ota::image_size()));
                break;
            }
            sim::log_line("[ota_test] all %u bytes ACKed and written", (unsigned)g_acked);
            g_stage = Stage::kEnd;
            break;
        }
        case Stage::kEnd: {
            const uint8_t end[2] = {0x4F, 0x03};
            ctrl->simWrite(end, sizeof(end));
            g_stage = Stage::kDoneWait;
            break;
        }
        case Stage::kDoneWait: {
            if (!readNotify(&type, &code, &payload)) break;
            if (type == 0x84) {
                fail("END returned ERROR code " + std::to_string(code));
                break;
            }
            if (type != 0x83 || le32(payload, 0) != g_total) {
                fail("expected DONE(total)");
                break;
            }
            if (sim_ota::boot_slot() != 1 || sim_ota::boot_set_count() != 1) {
                fail("boot partition was not switched to slot 1");
                break;
            }
            if (services::ota().state() != State::kDone) {
                fail("service state is not Done");
                break;
            }
            sim::log_line("[ota_test] DONE(%u), boot slot switched to 1", (unsigned)g_total);
            g_stage = Stage::kRebootWait;
            break;
        }
        case Stage::kRebootWait: {
            if (sim_ota::restart_count() < 1) break;
            if (sim_ota::last_restart_boot_slot() != 1) {
                fail("restart used wrong boot slot");
                break;
            }
            sim::log_line("[ota_test] restart requested on slot 1");
            g_stage = Stage::kPass;
            std::fprintf(stderr, "[ota_test] PASS: PROBE + INFO + START + Data(flow control) + END + DONE + reboot(slot 1)\n");
            break;
        }
        default:
            break;
    }
}

bool passed() { return g_stage == Stage::kPass; }
bool finished() { return g_stage == Stage::kPass || g_stage == Stage::kFail; }

} // namespace sim_ota_test
