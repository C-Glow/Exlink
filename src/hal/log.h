#pragma once

#include <cstdarg>
#include <cstdint>
#include <cstddef>

/* 统一日志模块（输出到 UART0）。
 *
 * 目的：把散落各处的 Serial.println 收敛到一处，带上启动以来的毫秒数、等级和
 * 模块标签 —— 串口里既能看到启动时序，也能按等级滤掉噪音。
 *
 * 约束（与 AGENTS.md 的日志规则对齐）：
 *  - 单条日志硬上限 100 字节，超长截断而不是分片：分片会把一条日志变成多行。
 *  - 禁止在 ISR 和 BLE 回调（NimBLE 任务）里调用：底层是阻塞式 UART 写，那里
 *    只累计计数，由主循环打印。
 *  - 输出走 hal::serial（UART0 的唯一持有者），不直接碰 Serial。
 *
 * 普通用法：hal::log::info("INA", "ready, %u samples", n);
 * 热路径可先用 enabled() 判一次，省掉格式化开销。
 */

#if defined(__GNUC__) || defined(__clang__)
#define EXLINK_LOG_PRINTF(fmt_idx, arg_idx) __attribute__((format(printf, fmt_idx, arg_idx)))
#else
#define EXLINK_LOG_PRINTF(fmt_idx, arg_idx)
#endif

namespace hal {
namespace log {

enum class Level : uint8_t {
    Error = 0, // 功能不可用
    Warn  = 1, // 异常但已降级/重试
    Info  = 2, // 状态变化（默认级别）
    Debug = 3, // 细节追踪
};

/** 设置过滤级别；低于该级别的调用直接返回，不格式化也不占串口。 */
void set_level(Level lv);

/** 当前过滤级别。 */
Level level();

/** 该级别是否会被输出。 */
bool enabled(Level lv);

/* 输出槽：一行日志（已含换行）交给谁。默认写 UART0，
 * 仿真器把它换成控制台 —— 否则日志会被仿真的 --quiet 一起压掉，
 * 无人值守自检就拿不到证据了。 */
using Sink = void (*)(const char* line, size_t len);

/** 替换输出槽；传 nullptr 恢复默认的 UART0。 */
void set_sink(Sink sink);

/** 核心输出（va_list 形式）；tag 为空时打印 '-'。 */
EXLINK_LOG_PRINTF(3, 0)
void write_v(Level lv, const char* tag, const char* fmt, va_list ap);

/** 核心输出（可变参数形式）。 */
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
