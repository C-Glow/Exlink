#include "hal/serial.h"

#include <Arduino.h>

namespace hal {
namespace serial {
namespace {

// 行缓冲足够容纳一条 UART 命令；超长行截断但仍按行结束符分隔，
// 不丢弃残留字节，避免与下一行拼接成乱码。
char     g_line[96];
uint32_t g_len = 0;
bool     g_overflow = false;

} // namespace

void begin(uint32_t baud) { Serial.begin(baud); }
void end() { Serial.end(); }

size_t read_line(char* out, size_t cap) {
    if (!out || cap == 0) return 0;
    while (Serial.available() > 0) {
        int c = Serial.read();
        if (c < 0) break;
        if (c == '\n') {
            size_t n = g_len < cap - 1 ? g_len : cap - 1;
            for (size_t i = 0; i < n; i++) out[i] = g_line[i];
            out[n] = '\0';
            g_len = 0;
            g_overflow = false;
            return n;
        }
        if (c == '\r') continue;
        if (g_len < sizeof(g_line) - 1) {
            g_line[g_len++] = (char)c;
        } else {
            g_overflow = true;
        }
    }
    return 0;
}

size_t write(const uint8_t* data, size_t len) {
    if (!data || len == 0) return 0;
    return Serial.write(data, len);
}

int available() { return Serial.available(); }

} // namespace serial
} // namespace hal
