#include "hal/log.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>

#include "hal/serial.h"

/* 编译期默认级别：-DEXLINK_LOG_LEVEL=0..3，越大越啰嗦；默认 Info。 */
#ifndef EXLINK_LOG_LEVEL
#define EXLINK_LOG_LEVEL 2
#endif

#if EXLINK_LOG_LEVEL < 0
#undef EXLINK_LOG_LEVEL
#define EXLINK_LOG_LEVEL 0
#elif EXLINK_LOG_LEVEL > 3
#undef EXLINK_LOG_LEVEL
#define EXLINK_LOG_LEVEL 3
#endif

namespace hal {
namespace log {
namespace {

/* 与 AGENTS.md 的日志规则一致：单条不超过 100 字节（含换行），超长截断。 */
constexpr size_t kLineMax = 100;

Level g_level = static_cast<Level>(EXLINK_LOG_LEVEL);

Sink g_sink = nullptr;

char level_char(Level lv) {
    switch (lv) {
    case Level::Error:
        return 'E';
    case Level::Warn:
        return 'W';
    case Level::Info:
        return 'I';
    case Level::Debug:
        return 'D';
    }
    return 'D';
}

} // namespace

void set_level(Level lv) { g_level = lv; }

void set_sink(Sink sink) { g_sink = sink; }

Level level() { return g_level; }

bool enabled(Level lv) { return static_cast<uint8_t>(lv) <= static_cast<uint8_t>(g_level); }

void write_v(Level lv, const char* tag, const char* fmt, va_list ap) {
    if (!enabled(lv) || !fmt) return;

    /* 先在栈上拼成完整一行，再一次性写出：多任务下分多次 UART 写会让两行日志
     * 的字节互相穿插。前缀里的 millis 让串口能还原启动时序。 */
    char line[kLineMax + 1];
    const int head = snprintf(line, sizeof(line), "[%lu][%c][%s] ", static_cast<unsigned long>(millis()),
                              level_char(lv), tag ? tag : "-");
    size_t used = (head < 0) ? 0 : static_cast<size_t>(head);
    if (used >= kLineMax) {
        used = kLineMax; // 标签本身就撑满了整行，正文只能丢
    } else {
        vsnprintf(line + used, sizeof(line) - used, fmt, ap);
    }

    size_t len = strnlen(line, kLineMax);
    if (len >= kLineMax) len = kLineMax - 1; // 留一个字节放换行
    line[len++] = '\n';
    if (g_sink) {
        g_sink(line, len);
    } else {
        hal::serial::write(reinterpret_cast<const uint8_t*>(line), len);
    }
}

void write(Level lv, const char* tag, const char* fmt, ...) {
    if (!enabled(lv)) return;
    va_list ap;
    va_start(ap, fmt);
    write_v(lv, tag, fmt, ap);
    va_end(ap);
}

} // namespace log
} // namespace hal
