#pragma once
#include <cstdint>

#include "domain/ota_boot_guard.h"
#include "domain/ota_protocol.h"

/**
 * @brief OTA 双槽 Flash 操作封装：定位分区、顺序写镜像、描述符校验、NVS 启动记录与重启。
 *
 * 只暴露纯类型；ESP-IDF 句柄与错误码留在 .cpp。
 */
namespace drivers {
namespace ota_flash {

enum class Error : uint8_t {
    kOk = 0,
    kUnavailable,
    kBadSize,
    kBegin,
    kWrite,
    kFinish,
    kVerify,
    kNvs,
    kSetBoot,
};

/** @brief 双 OTA 槽是否可用（存在且候选槽容量大于 0）。 */
bool available();
/** @brief 当前运行槽号：0 或 1；不可用时返回 0。 */
uint8_t running_slot();
/** @brief 下一个可写入槽号：0 或 1；不可用时返回 0。 */
uint8_t inactive_slot();
/** @brief 候选槽容量（字节）；不可用时返回 0。 */
uint32_t slot_capacity();

/** @brief 开始一次 OTA 会话。失败时 last_error() 给出原因。 */
bool begin(uint32_t total_size);
/** @brief 顺序追加镜像数据。 */
bool write(const uint8_t* data, uint32_t len);
/**
 * @brief 结束并校验镜像（esp_ota_end + 应用描述符 project_name 比对）。
 * @param info 非空时写入当前会话的能力/状态信息。
 */
bool finish(domain::ota::ImageInfo* info = nullptr);
/** @brief 中止进行中的会话（无进行中会话时安全返回）。 */
void abort();
/** @brief 最近一次操作的错误原因。 */
Error last_error();

/** @brief 设置下次启动槽。 */
bool set_boot_partition(uint8_t slot);
/** @brief 请求设备重启。 */
void restart();
/** @brief 将当前运行镜像标记为有效并取消 Pending Verify。 */
void mark_running_valid();

/** @brief 读取 NVS 启动记录；不存在或长度不符返回 false。 */
bool load_boot_record(domain::ota::OtaBootRecord* out);
/** @brief 写入 NVS 启动记录。 */
bool save_boot_record(const domain::ota::OtaBootRecord& rec);
/** @brief 清除 NVS 启动记录（不存在也返回 true）。 */
bool clear_boot_record();

/** @brief 当前运行镜像版本字符串；不可用时返回空串（用于界面/日志）。 */
const char* running_version();

} // namespace ota_flash
} // namespace drivers
