#pragma once

#include <cstdarg>
#include <cstdint>
#include <cstddef>

/**
 * @file log.h
 * @brief 统一日志模块，默认输出到 UART0。
 *
 * 每条日志带启动毫秒数、等级与模块标签，可按等级过滤。
 *
 * @note 单条日志硬上限 100 字节，超长截断，不分片。
 * @note 禁止在 ISR 和 BLE 回调中调用：底层为阻塞式 UART 写，
 *       回调中只累计计数，由主循环打印。
 *
 * 热路径可先用 enabled() 判断再拼装参数，省掉格式化开销。
 */

#if defined(__GNUC__) || defined(__clang__)
#define EXLINK_LOG_PRINTF(fmt_idx, arg_idx) __attribute__((format(printf, fmt_idx, arg_idx)))
#else
#define EXLINK_LOG_PRINTF(fmt_idx, arg_idx)
#endif

namespace hal {
namespace log {

enum class Level : uint8_t {
    Error = 0, ///< 功能不可用
    Warn  = 1, ///< 异常但已降级或重试
    Info  = 2, ///< 状态变化（默认级别）
    Debug = 3, ///< 细节追踪
};

/** @brief 设置过滤级别；低于该级别的调用直接返回。 */
void set_level(Level lv);

/** @brief 返回当前过滤级别。 */
Level level();

/** @brief 判断 @p lv 级别是否会被输出。 */
bool enabled(Level lv);

/**
 * @brief 日志输出槽：接收已含换行的一行日志。
 *
 * 默认写 UART0；仿真器替换为控制台，避免日志被 --quiet 一并抑制。
 */
using Sink = void (*)(const char* line, size_t len);

/** @brief 替换输出槽；传 nullptr 恢复默认 UART0。 */
void set_sink(Sink sink);

/**
 * @brief 核心输出（va_list 形式）。
 * @param lv 日志级别。
 * @param tag 模块标签；为空时打印 '-'。
 * @param fmt printf 风格格式串。
 * @param ap 可变参数列表。
 */
EXLINK_LOG_PRINTF(3, 0)
void write_v(Level lv, const char* tag, const char* fmt, va_list ap);

/**
 * @brief 核心输出（可变参数形式）。
 * @param lv 日志级别。
 * @param tag 模块标签。
 * @param fmt printf 风格格式串。
 */
EXLINK_LOG_PRINTF(3, 4)
void write(Level lv, const char* tag, const char* fmt, ...);

EXLINK_LOG_PRINTF(2, 3)
inline void error(const char* tag, const char* fmt, ...) {
    if (!enabled(Level::Error)) return;
    va_list ap;
    va_start(ap, fmt);
    write_v(Level::Error, tag, fmt, ap);
    va_end(ap);
}

EXLINK_LOG_PRINTF(2, 3)
inline void warn(const char* tag, const char* fmt, ...) {
    if (!enabled(Level::Warn)) return;
    va_list ap;
    va_start(ap, fmt);
    write_v(Level::Warn, tag, fmt, ap);
    va_end(ap);
}

EXLINK_LOG_PRINTF(2, 3)
inline void info(const char* tag, const char* fmt, ...) {
    if (!enabled(Level::Info)) return;
    va_list ap;
    va_start(ap, fmt);
    write_v(Level::Info, tag, fmt, ap);
    va_end(ap);
}

EXLINK_LOG_PRINTF(2, 3)
inline void debug(const char* tag, const char* fmt, ...) {
    if (!enabled(Level::Debug)) return;
    va_list ap;
    va_start(ap, fmt);
    write_v(Level::Debug, tag, fmt, ap);
    va_end(ap);
}

} // namespace log
} // namespace hal
