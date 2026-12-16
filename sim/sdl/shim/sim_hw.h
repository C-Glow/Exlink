#pragma once
/**
 * @file sim_hw.h
 * @brief Exlink PC 仿真硬件模型接口。
 *
 * 用 PC 上可运行的模型替换固件依赖的硬件（I2C 总线、INA226、数字电位器、ADC、PCNT、
 * 串口、BLE），让 App / HAL / LVGL 的真实代码无需修改即可运行。
 *
 * 约定：
 * - 模型只提供物理量（电压、电流、频率、原始 ADC 码），不模拟芯片时序细节。
 * - 模型参数可在运行时用 F1 / F2 / F3 调整，也可用环境变量初始化。
 */
#include <cstdint>
#include <cstddef>
#include <string>

namespace sim {

/** @brief 板级模型参数与可调输入源。 */
struct HwConfig {
    double loadOhm = 2.2;             ///< 数控电源假负载（Ω），输出电流 = 输出电压 / 负载

    /// 数字电位器位置到输出电压的三点标定，取自 power_app 的 11V / 5V / 3V3 预设。
    int    potA = 0x10;  double voltA = 11.0;
    int    potB = 0x2C;  double voltB = 5.0;
    int    potC = 0x56;  double voltC = 3.3;

    double adcFreqHz    = 60.0;       ///< 模拟正弦频率：与每帧 64 点对齐，一屏约一个周期
    double adcAmplitude = 1500.0;     ///< 12bit 峰值，峰峰值 3000
    double adcOffset    = 2048.0;     ///< 直流偏置

    int    pcntFreqHz = 1000;         ///< 频率计输入（PCNT 计数源）频率
    bool   bleConnected = false;      ///< BLE 是否已连接，F2 切换
    bool   serialInject = false;      ///< 是否注入模拟串口行，F3 切换
};

/** @brief 返回全局模型配置。 */
HwConfig& config();
/** @brief 用环境变量覆盖模型配置，供无头测试使用。 */
void      config_from_env();

/** @brief 虚拟 I2C 从设备接口。 */
class I2CDevice {
public:
    virtual ~I2CDevice() = default;
    /** @brief 设备是否在线，用于扫描与探测。 */
    virtual bool present() const { return true; }
    /** @brief 主机写入；@p data[0] 通常为寄存器地址。 */
    virtual void onWrite(const uint8_t* data, size_t n) = 0;
    /** @brief 主机读取；按上一次写入的寄存器地址填充 @p n 字节（大端）。 */
    virtual void onRead(uint8_t* out, size_t n) = 0;
};

/** @brief 挂载板载器件模型，幂等。 */
void    devices_attach();
/** @brief 在 @p addr 挂载从设备 @p dev。 */
void    i2c_attach(uint8_t addr, I2CDevice* dev);
/** @brief 探测设备；@return 0 表示 ACK。 */
uint8_t i2c_probe(uint8_t addr);
/** @brief 向设备写入数据；@return 0 表示 ACK。 */
uint8_t i2c_write(uint8_t addr, const uint8_t* d, size_t n);
/** @brief 从设备读取 @p n 字节；@return 实际读取的字节数。 */
size_t  i2c_read(uint8_t addr, uint8_t* out, size_t n);
/** @brief 枚举在线地址写入 @p out；@return 地址数量，最多 @p max 个。 */
int     i2c_addresses(uint8_t* out, int max);

constexpr uint8_t ADDR_TOUCH   = 0x15;  ///< CST816T 触摸控制器
constexpr uint8_t ADDR_DIGIPOT = 0x2F;  ///< MCP4017 数字电位器
constexpr uint8_t ADDR_INA226  = 0x40;  ///< INA226 功率计

/** @brief 读取数字电位器当前位置。 */
uint8_t board_digipot();
/** @brief 设置数字电位器位置。 */
void    board_set_digipot(uint8_t pos);
/** @brief 由电位器位置换算数控电源输出电压。 */
double  board_output_volts();
/** @brief 计算当前负载电流（输出电压 / 负载电阻）。 */
double  board_load_amps();
/** @brief 数控电源输出是否开启。 */
bool    board_output_enabled();
/** @brief 开关数控电源输出。 */
void    board_set_output(bool on);

/** @brief 采样一次模拟输入；@return 12bit 正弦波码值。 */
uint16_t adc_sample();

/** @brief 输出 GPIO 电平。 */
void gpio_write(int pin, int val);
/** @brief 读取 GPIO 电平。 */
int  gpio_read(int pin);

/** @brief 虚拟串口 RX 缓冲区可读字节数。 */
int         serial_available();
/** @brief 从虚拟串口 RX 缓冲区读取一个字节，无数据返回 -1。 */
int         serial_read();
/** @brief 预读虚拟串口 RX 缓冲区下一个字节，不消费。 */
int         serial_peek();
/** @brief 读取一行直到 @p term；超时或空行返回空字符串。 */
std::string serial_read_until(char term);
/** @brief 将固件写入的字符回显到控制台。 */
void        serial_echo(char c);
/** @brief 将固件写入的字符串回显到控制台。 */
void        serial_echo_str(const char* s);
/** @brief 由按键或脚本向 RX 缓冲区注入一行。 */
void        serial_inject(const char* s);

/** @brief 返回模拟的 BLE 连接状态。 */
bool ble_connected();
/** @brief 设置模拟的 BLE 连接状态。 */
void ble_set_connected(bool on);

/** @brief 当前仿真时钟（毫秒）。 */
uint32_t now_ms();
/** @brief 仿真用延时；不阻塞主线程。 */
void     sim_delay(uint32_t ms);
/** @brief 输出一行原始日志。 */
void     log_raw(const char* s);
/** @brief 按 printf 格式输出仿真日志。 */
void     log_line(const char* fmt, ...);
/** @brief 静默固件噪声日志，只保留仿真自身输出。 */
void     log_set_quiet(bool quiet);

/**
 * @brief 快进模式下人为推进的虚拟时钟。
 *
 * --fast 时真实时间几乎不流逝，但 PCNT / ADC 等依赖经过时间的模型必须照常推进，
 * 否则频率计永远读 0。虚拟时钟在正常模式等于真实时间，快进模式为真实时间加固定步进。
 */
void     clock_set_fast(bool on);
/** @brief 仅快进模式生效，推进虚拟时钟 @p ms 毫秒。 */
void     clock_advance(uint32_t ms);
/** @brief 返回虚拟时钟（毫秒）。 */
uint32_t clock_ms();
/** @brief 返回虚拟时钟（秒）。 */
double   clock_seconds();

} // namespace sim
