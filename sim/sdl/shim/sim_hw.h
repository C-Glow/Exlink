#pragma once
/**
 * Exlink PC 仿真 —— 硬件模型接口
 *
 * 目的：把固件依赖的每一件硬件（I2C 总线、INA226、数字电位器、ADC、PCNT、串口、BLE）
 *       换成 PC 上可运行的模型，让 App / HAL / LVGL 的真实代码原封不动地跑起来。
 *
 * 约定：
 *   - 模型只提供物理量（电压、电流、频率、原始 ADC 码），不模拟芯片时序细节。
 *   - 所有模型参数可在运行时用 F1 / F2 / F3 键调整，也可用环境变量初始化。
 */
#include <cstdint>
#include <cstddef>
#include <string>

namespace sim {

/* ============================ 板级模型参数 ============================ */

struct HwConfig {
    /* 数控电源的假负载（Ω）：输出电流 = 输出电压 / 负载 */
    double loadOhm = 2.2;

    /* 数字电位器位置 → 输出电压 的三点标定，
     * 取自固件 power_app 的 11V / 5V / 3V3 预设（0x10 / 0x2C / 0x56）。 */
    int    potA = 0x10;  double voltA = 11.0;
    int    potB = 0x2C;  double voltB = 5.0;
    int    potC = 0x56;  double voltC = 3.3;

    /* 示波器 / 电压表的模拟输入波形 */
    double adcFreqHz    = 60.0;   /* 正弦频率：与「每帧 64 点」对齐，一屏约一个周期 */
    double adcAmplitude = 1500.0; /* 峰值（12bit 码，峰峰 3000） */
    double adcOffset    = 2048.0; /* 直流偏置 */

    /* 频率计输入（PCNT 计数源） */
    int    pcntFreqHz = 1000;

    /* BLE 是否已连接（F2 切换） */
    bool   bleConnected = false;

    /* 模拟串口输入是否开启（F3 切换注入测试行） */
    bool   serialInject = false;
};

HwConfig& config();
void      config_from_env();

/* ============================== 虚拟 I2C ============================== */

class I2CDevice {
public:
    virtual ~I2CDevice() = default;
    /* 设备是否在线（用于扫描 / 探测） */
    virtual bool present() const { return true; }
    /* 主机写入：data[0] 通常是寄存器地址 */
    virtual void onWrite(const uint8_t* data, size_t n) = 0;
    /* 主机读取：按上一次写入的寄存器地址填 n 字节（大端） */
    virtual void onRead(uint8_t* out, size_t n) = 0;
};

void    devices_attach();                                     /* 挂载板载器件模型（幂等） */
void    i2c_attach(uint8_t addr, I2CDevice* dev);
uint8_t i2c_probe(uint8_t addr);                             /* 0 = ACK */
uint8_t i2c_write(uint8_t addr, const uint8_t* d, size_t n); /* 0 = ACK */
size_t  i2c_read(uint8_t addr, uint8_t* out, size_t n);
int     i2c_addresses(uint8_t* out, int max);                /* 枚举在线地址 */

/* 板载设备地址（I2C SCAN 界面会扫到它们） */
constexpr uint8_t ADDR_TOUCH   = 0x15; /* CST816T */
constexpr uint8_t ADDR_DIGIPOT = 0x2F; /* MCP4017 */
constexpr uint8_t ADDR_INA226  = 0x40; /* INA226 */

/* ============================ 数控电源模型 ============================ */

uint8_t board_digipot();
void    board_set_digipot(uint8_t pos);
double  board_output_volts(); /* 由电位器位置换算 */
double  board_load_amps();    /* 输出电压 / 负载电阻 */
bool    board_output_enabled();
void    board_set_output(bool on);

/* ============================== 模拟量 ============================== */

uint16_t adc_sample(); /* 12bit，正弦波（示波器 / 电压表） */

/* ============================== GPIO ============================== */

void gpio_write(int pin, int val);
int  gpio_read(int pin);

/* ============================== 串口 RX ============================== */

int         serial_available();
int         serial_read();
int         serial_peek();
std::string serial_read_until(char term);
void        serial_echo(char c);          /* 固件写串口 → 控制台 */
void        serial_echo_str(const char* s);
void        serial_inject(const char* s); /* 外部（按键/脚本）注入一行 */

/* =============================== BLE =============================== */

bool ble_connected();
void ble_set_connected(bool on);

/* =============================== 杂项 =============================== */

uint32_t now_ms();
void     sim_delay(uint32_t ms);
void     log_raw(const char* s);
void     log_line(const char* fmt, ...);
void     log_set_quiet(bool quiet);

/* ============================ 仿真时钟 ============================
 * 快进模式（--fast）下真实时间几乎不流逝，但 PCNT / ADC 这些
 * 依赖「经过了多少时间」的模型必须照常推进，否则频率计永远读 0。
 * 因此维护一个虚拟时钟：正常模式 = 真实时间，快进模式 = 真实时间 + 固定步进。
 */
void     clock_set_fast(bool on);
void     clock_advance(uint32_t ms);
uint32_t clock_ms();      /* 虚拟时钟（毫秒） */
double   clock_seconds(); /* 虚拟时钟（秒） */

} // namespace sim
