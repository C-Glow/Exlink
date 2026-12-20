#pragma once
#include <cstdint>

/**
 * @file ota_boot_guard.h
 * @brief OTA 试启动计数与回滚决策（纯逻辑）。
 *
 * 记录放在 NVS；本模块只负责根据“本次运行的槽 + 记录”决定动作，
 * 持久化与重启由驱动层执行。
 */
namespace domain {
namespace ota {

constexpr uint32_t kBootRecordMagic = 0x4F544152u;  ///< "OTAR"
constexpr uint8_t  kBootRecordVersion = 1;
constexpr uint8_t  kBootPhaseTrial = 1;

/** @brief NVS 持久化的 OTA 试启动记录（12 字节）。 */
struct OtaBootRecord {
    uint32_t magic;
    uint8_t  version;
    uint8_t  phase;
    uint8_t  candidateSlot;
    uint8_t  attempts;
    uint8_t  fallbackSlot;
    uint8_t  reserved[3];
};
static_assert(sizeof(OtaBootRecord) == 12, "OtaBootRecord must stay 12 bytes");

enum class BootGuardAction : uint8_t {
    kNone = 0,       ///< 无动作
    kClearRecord,    ///< 旧槽（或无效记录）启动：清记录并确认有效
    kPersistTrial,   ///< 候选槽试启动：attempts 已递增，持久化后再延时确认
    kRollback,       ///< 候选槽试启动次数超限：切回 fallback 槽并重启
};

struct BootGuardResult {
    BootGuardAction action = BootGuardAction::kNone;
    OtaBootRecord   record{};
};

/** @brief 记录字段是否自洽（magic/version/phase/槽号）。 */
bool ota_boot_record_valid(const OtaBootRecord& rec);

/**
 * @brief 计算启动时的回滚决策。
 * @param rec 从 NVS 读出的记录（调用方保证是读成功的数据）。
 * @param runningSlot 当前运行的 OTA 槽号（0 或 1）。
 * @param maxTrialBoots 允许的最大试启动次数，0 时按 1 处理。
 */
BootGuardResult ota_boot_guard_evaluate(const OtaBootRecord& rec, uint8_t runningSlot,
                                        uint8_t maxTrialBoots = 3);

} // namespace ota
} // namespace domain
