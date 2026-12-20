#pragma once
#include <cstddef>
#include <cstdint>

/**
 * @file ota_protocol.h
 * @brief BLE OTA 二进制协议常量、编解码与校验（纯逻辑，不依赖平台头）。
 *
 * 帧格式与错误码见 docs/superpowers/specs/2026-12-20-exlink-ble-ota-design.md 第 5 节。
 */
namespace domain {
namespace ota {

constexpr uint8_t kFrameMagic = 0x4F;
constexpr uint8_t kProtoVersion = 1;
constexpr uint16_t kMaxChunk = 504;        ///< 单条 Data 帧数据上限
constexpr uint16_t kWindowBytes = 8192;    ///< 流控窗口
constexpr uint32_t kRingBytes = 16384;     ///< 单条 BLE 写记录环容量
constexpr uint16_t kMaxControlPayload = 508;
constexpr uint16_t kMaxFrameBytes = 510;   ///< Control/Data 单次写上限
constexpr uint16_t kMaxRingRecord = 3 + kMaxFrameBytes;
constexpr uint32_t kAckThresholdBytes = 4096;
constexpr uint32_t kArmTimeoutMs = 120000;
constexpr uint32_t kSessionTimeoutMs = 30000;
constexpr uint32_t kConfirmDelayMs = 10000;
constexpr uint32_t kRebootDelayMs = 600;
constexpr uint32_t kMaxTrialBoots = 3;
constexpr uint8_t kImageMagic = 0xE9;

/** @brief 对端可见的会话状态。 */
enum class State : uint8_t {
    kIdle = 0,
    kReady = 1,
    kReceiving = 2,
    kDone = 3,
    kError = 4,
};

/** @brief 协议错误码。 */
enum class Error : uint8_t {
    kOk = 0,
    kNotArmed,
    kBadState,
    kBadFrame,
    kTooLarge,
    kFlashBegin,
    kFlashWrite,
    kFlashFinish,
    kOffset,
    kSizeMismatch,
    kVerify,
    kSetBoot,
    kNvs,
    kOverflow,
    kInternal,
    kTimeout,
};

/** @brief Control 特征命令字。 */
enum class Command : uint8_t {
    kGetInfo = 0x01,
    kStart = 0x02,
    kEnd = 0x03,
    kAbort = 0x04,
    kGetStatus = 0x05,
    kProbe = 0x06,
};

/** @brief Status 通知类型。 */
enum class Notify : uint8_t {
    kInfo = 0x81,
    kAck = 0x82,
    kDone = 0x83,
    kError = 0x84,
    kStatus = 0x85,
};

/** @brief INFO 能力信息。 */
struct ImageInfo {
    uint32_t totalSize = 0;
    uint8_t  runningSlot = 0;
    uint16_t maxChunk = kMaxChunk;
    uint16_t windowBytes = kWindowBytes;
    uint32_t maxImageSize = 0;
};

/** @brief 解析后的 Control 帧视图。 */
struct ControlView {
    Command      cmd = Command::kGetInfo;
    const uint8_t* payload = nullptr;
    uint16_t     payloadLen = 0;
};

/** @brief 解析后的 Data 帧视图。 */
struct DataView {
    uint32_t offset = 0;
    uint16_t len = 0;
    const uint8_t* data = nullptr;
};

uint16_t read_u16(const uint8_t* p);
uint32_t read_u32(const uint8_t* p);
void write_u16(uint8_t* p, uint16_t v);
void write_u32(uint8_t* p, uint32_t v);

/** @brief 是否为本固件认识的命令字。 */
bool is_valid_command(uint8_t cmd);

/**
 * @brief 解析 Control 写帧（结构检查，不检查各命令 payload 长度）。
 * @return 魔数错误、长度不足或超过 510 字节返回 false。
 */
bool parse_control(const uint8_t* data, uint16_t len, ControlView* out);

/**
 * @brief 解析 Data 写帧。
 * @return 结构非法（长度、len 字段与实际不符、chunk 为 0 或超过 504）返回 false。
 */
bool parse_data(const uint8_t* data, uint16_t len, DataView* out);

/** @brief 固件镜像首字节必须为 0xE9。 */
bool is_image_header_valid(const uint8_t* data, uint16_t len);

// 以下 encode_* 只写 payload 到 out，返回 payload 字节数；cap 不足返回 0。
uint16_t encode_info(uint8_t* out, uint16_t cap, const ImageInfo& info);
uint16_t encode_status(uint8_t* out, uint16_t cap, State state, Error lastError,
                       uint32_t received, uint32_t total);
/** @brief PROBE 响应：在 STATUS 10B 负载后追加实际收到的控制帧长度（2B）。 */
uint16_t encode_probe_status(uint8_t* out, uint16_t cap, State state, Error lastError,
                             uint32_t received, uint32_t total, uint16_t echoedLen);
uint16_t encode_ack(uint8_t* out, uint16_t cap, uint32_t received);
uint16_t encode_done(uint8_t* out, uint16_t cap, uint32_t received);
uint16_t encode_error(uint8_t* out, uint16_t cap, uint32_t received);

} // namespace ota
} // namespace domain
