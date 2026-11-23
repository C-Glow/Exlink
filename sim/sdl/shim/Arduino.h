#pragma once
/**
 * Exlink PC 仿真 —— Arduino API 替身
 *
 * 只实现固件实际调用到的接口（Serial / millis / delay / pinMode / digitalWrite /
 * analogRead / ledc / map / constrain / String / 位操作宏）。
 * 不引 TFT_eSPI、不引 ESP-IDF，纯标准 C++。
 */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <cstdarg>
#include <cctype>
#include <string>
#include <chrono>

/* INA 库用 ARDUINO 判断是否 include Arduino.h */
#ifndef ARDUINO
#define ARDUINO 100
#endif

#include "binary.h"

#include "sim_hw.h"

/* ------------------------------ 基础类型 ------------------------------ */

typedef uint8_t  byte;
typedef bool     boolean;
typedef uint16_t word;

#define HIGH 1
#define LOW  0
#define INPUT          0
#define OUTPUT         1
#define INPUT_PULLUP   2
#define INPUT_PULLDOWN 3

#define PROGMEM
#define IRAM_ATTR
#define ICACHE_RAM_ATTR
#define F(x) (x)

/* ------------------------------ 位操作 ------------------------------ */

#ifndef bitRead
#define bitRead(value, bit)            (((value) >> (bit)) & 0x01)
#endif
#ifndef bitSet
#define bitSet(value, bit)             ((value) |= (1UL << (bit)))
#endif
#ifndef bitClear
#define bitClear(value, bit)           ((value) &= ~(1UL << (bit)))
#endif
#ifndef bitWrite
#define bitWrite(value, bit, bitvalue) ((bitvalue) ? bitSet(value, bit) : bitClear(value, bit))
#endif
#ifndef _BV
#define _BV(bit) (1UL << (bit))
#endif
#ifndef lowByte
#define lowByte(w)  ((uint8_t)((w) & 0xff))
#endif
#ifndef highByte
#define highByte(w) ((uint8_t)((w) >> 8))
#endif

/* ------------------------------ 时间 ------------------------------ */

inline uint32_t millis() { return sim::now_ms(); }

inline uint32_t micros() {
    using namespace std::chrono;
    return (uint32_t)duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

/* 仿真里 delay 只做最小让步，避免把 UI 卡死（固件里 delay(5)/delay(100) 会拖住整帧） */
inline void delay(uint32_t ms) { sim::sim_delay(ms); }
inline void delayMicroseconds(uint32_t) {}
inline void yield() {}

/* ------------------------------ 数学助手 ------------------------------ */

/* 与 Arduino 同名同义：把 x 从 [inMin,inMax] 线性映射到 [outMin,outMax] */
inline long map(long x, long inMin, long inMax, long outMin, long outMax) {
    if (inMax == inMin) return outMin;
    return (x - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

template <typename T> inline T constrain(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline long  random(long max) { return max > 0 ? ::rand() % max : 0; }
inline long  random(long lo, long hi) { return hi > lo ? lo + ::rand() % (hi - lo) : lo; }

/* ------------------------------ GPIO / ADC ------------------------------ */

inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int val) { sim::gpio_write(pin, val); }
inline int  digitalRead(int pin) { return sim::gpio_read(pin); }
inline int  analogRead(int) { return (int)sim::adc_sample(); }
inline void analogWrite(int, int) {}
inline uint16_t analogReadMilliVolts(int) { return (uint16_t)(sim::adc_sample() * 3300 / 4095); }

/* ------------------------------ String ------------------------------ */

class String {
public:
    String() = default;
    String(const char* s) : s_(s ? s : "") {}
    String(const std::string& s) : s_(s) {}
    String(char c) : s_(1, c) {}
    explicit String(int v) : s_(std::to_string(v)) {}
    explicit String(long v) : s_(std::to_string(v)) {}
    explicit String(double v) : s_(std::to_string(v)) {}

    const char*  c_str() const { return s_.c_str(); }
    unsigned int length() const { return (unsigned int)s_.size(); }
    char operator[](int i) const { return (i >= 0 && i < (int)s_.size()) ? s_[(size_t)i] : '\0'; }
    String& operator+=(const char* o) { s_ += (o ? o : ""); return *this; }
    String& operator+=(const String& o) { s_ += o.s_; return *this; }
    String& operator+=(char c) { s_ += c; return *this; }
    bool operator==(const char* o) const { return s_ == (o ? o : ""); }
    bool operator==(const String& o) const { return s_ == o.s_; }
    int   toInt() const { return atoi(s_.c_str()); }
    float toFloat() const { return (float)atof(s_.c_str()); }
    void trim() {
        while (!s_.empty() && std::isspace((unsigned char)s_.back())) s_.pop_back();
        size_t i = 0;
        while (i < s_.size() && std::isspace((unsigned char)s_[i])) i++;
        s_.erase(0, i);
    }
private:
    std::string s_;
};

/* ------------------------------ Serial ------------------------------ */

class HardwareSerial {
public:
    void begin(unsigned long) {}
    void begin(unsigned long, int, int) {}
    void end() {}
    int  available() { return sim::serial_available(); }
    int  read() { return sim::serial_read(); }
    int  peek() { return sim::serial_peek(); }
    void flush() {}
    size_t write(uint8_t c) { sim::serial_echo((char)c); return 1; }
    size_t write(const uint8_t* p, size_t n) {
        for (size_t i = 0; i < n; i++) sim::serial_echo((char)p[i]);
        return n;
    }
    size_t print(const char* s) { sim::serial_echo_str(s); return s ? strlen(s) : 0; }
    size_t print(int v)   { sim::serial_echo_str(std::to_string(v).c_str()); return 1; }
    size_t print(long v)  { sim::serial_echo_str(std::to_string(v).c_str()); return 1; }
    size_t print(double v){ sim::serial_echo_str(std::to_string(v).c_str()); return 1; }
    size_t println(const char* s) { sim::log_line("%s", s ? s : ""); return s ? strlen(s) : 0; }
    size_t println() { sim::log_line("%s", ""); return 1; }
    size_t println(int v) { sim::log_line("%d", v); return 1; }
    size_t printf(const char* fmt, ...) {
        char buf[512];
        va_list ap; va_start(ap, fmt);
        vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        sim::log_raw(buf);
        return strlen(buf);
    }
    String readStringUntil(char term) { return String(sim::serial_read_until(term)); }
    String readString() { return String(sim::serial_read_until('\0')); }
    operator bool() const { return true; }
};

extern HardwareSerial Serial;
extern HardwareSerial Serial0;

/* ------------------------------ 定时器 ------------------------------ */

struct hw_timer_t { int dummy; };
inline hw_timer_t* timerBegin(uint32_t) { static hw_timer_t t; return &t; }
inline hw_timer_t* timerBegin(int, int, bool) { static hw_timer_t t; return &t; }
inline void timerAttachInterrupt(hw_timer_t*, void (*)(), bool) {}
inline void timerAttachInterrupt(hw_timer_t*, void (*)()) {}
inline void timerAlarm(hw_timer_t*, uint64_t, bool, uint32_t) {}
inline void timerAlarm(hw_timer_t*, uint64_t, bool) {}
inline void timerDetachInterrupt(hw_timer_t*) {}
inline void timerAlarmDisable(hw_timer_t*) {}
inline void timerAlarmEnable(hw_timer_t*) {}

/* ESP32 Arduino 核心把 esp32-hal-ledc.h 收进了 Arduino.h，
 * 固件里 tool_apps.cpp 直接调 ledc* 而不额外 include，这里保持同样的可见性。 */
#include "esp32-hal-ledc.h"
