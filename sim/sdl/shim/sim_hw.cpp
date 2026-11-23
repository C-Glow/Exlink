/**
 * Exlink PC 仿真 —— 硬件模型实现
 *
 * 这里把「一块 Exlink 板子」抽象成若干可运行的模型：
 *   - MCP4017 数字电位器：一个字节的位置，换算成数控电源输出电压
 *   - INA226 功率计：按真实寄存器协议（配置/标定/总线电压/电流/功率）应答
 *   - CST816T 触摸：只做地址应答（真实触摸走 SDL 鼠标，见 sim_main.cpp）
 *   - ADC / PCNT：正弦波与脉冲计数
 *   - 串口 RX 队列 + BLE 连接状态
 */
#include "sim_hw.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

namespace sim {

/* ============================== 全局状态 ============================== */

namespace {

HwConfig g_cfg;
bool     g_quiet = false;

struct I2CSlot {
    I2CDevice* dev = nullptr;
};
std::map<uint8_t, I2CSlot> g_i2c;

/* 数控电源状态 */
uint8_t g_digipot = 0x2C; /* 默认 5V（与固件 potValue_ 初值一致） */
bool    g_outputOn = true; /* 默认输出开启，仪表一进界面就有读数；F1 可关 */

/* 串口 */
std::string g_serialRx;

/* GPIO 电平表（引脚号 → 电平） */
std::map<int, int> g_gpio;

} // namespace

HwConfig& config() { return g_cfg; }

void log_set_quiet(bool quiet) { g_quiet = quiet; }

void log_raw(const char* s) {
    /* 固件 Serial.print 的原文，属于噪声源 → 受 --quiet 控制 */
    if (!s || g_quiet) return;
    fputs(s, stdout);
    fflush(stdout);
}

void log_line(const char* fmt, ...) {
    /* --quiet 只压制固件自己的串口噪声（Serial.println 等），
     * 带 [sim]/[digipot]/[ble]/[pcnt] 前缀的诊断行照常输出：
     * 无人值守自检要靠它们断言，否则等于把证据一起关掉了。 */
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    fputs("[fw] ", stdout);
    fputs(buf, stdout);
    fputc('\n', stdout);
    fflush(stdout);
}

/* ============================ 仿真时钟 ============================
 * 正常模式：虚拟时钟 = 真实经过时间。
 * 快进模式（--fast）：真实时间几乎不流逝，但 PCNT / ADC 依赖「经过多久」，
 *   所以额外累加一个固定步长，让这些模型照常推进（否则频率计永远读 0）。
 */

static bool     g_fastClock = false;
static uint32_t g_virtualMs = 0;

uint32_t real_ms() {
    using namespace std::chrono;
    static const auto t0 = steady_clock::now();
    return (uint32_t)duration_cast<milliseconds>(steady_clock::now() - t0).count();
}

void clock_set_fast(bool on) { g_fastClock = on; }

void clock_advance(uint32_t ms) {
    if (g_fastClock) g_virtualMs += ms;
}

uint32_t clock_ms() {
    return g_fastClock ? (real_ms() + g_virtualMs) : real_ms();
}

double clock_seconds() { return clock_ms() / 1000.0; }

uint32_t now_ms() { return clock_ms(); }

void sim_delay(uint32_t ms) {
    /* 不真的睡：固件里的 delay 只是节奏控制，仿真里让出 CPU 即可 */
    (void)ms;
}

/* ============================== 虚拟 I2C ============================== */

void i2c_attach(uint8_t addr, I2CDevice* dev) { g_i2c[addr].dev = dev; }

uint8_t i2c_probe(uint8_t addr) {
    auto it = g_i2c.find(addr);
    if (it == g_i2c.end() || !it->second.dev || !it->second.dev->present()) return 2; /* NACK */
    return 0;
}

uint8_t i2c_write(uint8_t addr, const uint8_t* d, size_t n) {
    auto it = g_i2c.find(addr);
    if (it == g_i2c.end() || !it->second.dev || !it->second.dev->present()) return 2;
    it->second.dev->onWrite(d, n);
    return 0;
}

size_t i2c_read(uint8_t addr, uint8_t* out, size_t n) {
    auto it = g_i2c.find(addr);
    if (it == g_i2c.end() || !it->second.dev || !it->second.dev->present()) {
        memset(out, 0xFF, n);
        return 0;
    }
    it->second.dev->onRead(out, n);
    return n;
}

int i2c_addresses(uint8_t* out, int max) {
    int n = 0;
    for (auto& kv : g_i2c) {
        if (kv.second.dev && kv.second.dev->present() && n < max) out[n++] = kv.first;
    }
    return n;
}

/* ============================ 数控电源模型 ============================ */

uint8_t board_digipot() { return g_digipot; }

void board_set_digipot(uint8_t pos) { g_digipot = pos; }

/* 电位器位置 → 输出电压：过 (potA,voltA) (potB,voltB) (potC,voltC) 的折线，
 * 位置越小电压越高（MCP4017 接在反馈网络里，阻值越小输出越高）。 */
double board_output_volts() {
    const HwConfig& c = g_cfg;
    struct P { double pos, volt; };
    P pts[3] = {{(double)c.potA, c.voltA}, {(double)c.potB, c.voltB}, {(double)c.potC, c.voltC}};
    std::sort(std::begin(pts), std::end(pts), [](const P& a, const P& b) { return a.pos < b.pos; });

    double p = (double)g_digipot;
    if (p <= pts[0].pos) return pts[0].volt;
    if (p >= pts[2].pos) return pts[2].volt;
    for (int i = 0; i < 2; i++) {
        if (p <= pts[i + 1].pos) {
            double t = (p - pts[i].pos) / (pts[i + 1].pos - pts[i].pos);
            return pts[i].volt + t * (pts[i + 1].volt - pts[i].volt);
        }
    }
    return pts[2].volt;
}

double board_load_amps() {
    double v = board_output_volts();
    if (g_cfg.loadOhm <= 1e-9) return 0.0;
    return v / g_cfg.loadOhm;
}

bool board_output_enabled() { return g_outputOn; }
void board_set_output(bool on) { g_outputOn = on; }

/* ============================== 模拟量 ============================== */

uint16_t adc_sample() {
    /* 关键：不能用 wall clock 做相位。
     * 固件每帧连续读 64 个样本（DSO），同一毫秒内 wall clock 不变，
     * 采到的就是同一个点，波形会被压成一条直线。
     * 真机上 ADC 是逐次转换的，因此这里用「采样序号」推进相位，
     * 相当于给模型一个固定的 ADC 采样率。 */
    /* 固件每帧读 64 点、约 60fps → 等效采样率 3840Hz。
     * 取这个值，一屏 64 点正好覆盖 60Hz 正弦的一个周期，波形可见。 */
    constexpr double kSampleRateHz = 3840.0;
    static uint64_t n = 0;
    double t = (double)(n++) / kSampleRateHz;

    double w     = 2.0 * 3.14159265358979 * g_cfg.adcFreqHz * t;
    double noise = ((rand() % 1000) / 1000.0 - 0.5) * 30.0;
    double v     = g_cfg.adcOffset + g_cfg.adcAmplitude * sin(w) + noise;

    /* 数控电源打开时，输入口也可能看到输出（板上互连） */
    if (g_outputOn) v = v * 0.5 + (board_output_volts() / 36.0 * 4095.0) * 0.5;
    if (v < 0) v = 0;
    if (v > 4095) v = 4095;
    return (uint16_t)v;
}

/* ============================== GPIO ============================== */

void gpio_write(int pin, int val) { g_gpio[pin] = val; }

int gpio_read(int pin) {
    /* 按键是接地式接法：仿真里没按就是 HIGH（上拉） */
    auto it = g_gpio.find(pin);
    if (it != g_gpio.end()) return it->second;
    return 1;
}

/* ============================== 串口 RX ============================== */

int serial_available() { return (int)g_serialRx.size(); }

int serial_read() {
    if (g_serialRx.empty()) return -1;
    char c = g_serialRx.front();
    g_serialRx.erase(g_serialRx.begin());
    return (unsigned char)c;
}

int serial_peek() {
    if (g_serialRx.empty()) return -1;
    return (unsigned char)g_serialRx.front();
}

std::string serial_read_until(char term) {
    if (g_serialRx.empty()) return std::string();
    size_t idx = (term == '\0') ? std::string::npos : g_serialRx.find(term);
    if (idx == std::string::npos) {
        std::string all = g_serialRx;
        g_serialRx.clear();
        return all;
    }
    std::string out = g_serialRx.substr(0, idx);
    g_serialRx.erase(0, idx + 1);
    return out;
}

void serial_echo(char c) {
    if (g_quiet) return;
    fputc(c, stdout);
    fflush(stdout);
}

void serial_echo_str(const char* s) {
    if (g_quiet || !s) return;
    fputs(s, stdout);
    fflush(stdout);
}

void serial_inject(const char* s) {
    if (!s) return;
    g_serialRx += s;
}

/* =============================== BLE =============================== */

bool ble_connected() { return g_cfg.bleConnected; }
void ble_set_connected(bool on) { g_cfg.bleConnected = on; }

/* ============================ 环境变量 ============================ */

static double env_num(const char* name, double def) {
    const char* v = getenv(name);
    if (!v || !*v) return def;
    return atof(v);
}

void config_from_env() {
    g_cfg.loadOhm      = env_num("EXLINK_LOAD_OHM", g_cfg.loadOhm);
    g_cfg.adcFreqHz    = env_num("EXLINK_ADC_HZ", g_cfg.adcFreqHz);
    g_cfg.adcAmplitude = env_num("EXLINK_ADC_AMP", g_cfg.adcAmplitude);
    g_cfg.pcntFreqHz   = (int)env_num("EXLINK_PCNT_HZ", g_cfg.pcntFreqHz);
    double pot         = env_num("EXLINK_POT", g_digipot);
    g_digipot          = (uint8_t)((int)pot & 0xFF);
}

} // namespace sim
