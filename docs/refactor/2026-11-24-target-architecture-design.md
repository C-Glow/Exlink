# Exlink 固件目标架构详细设计

日期：2026-11-24
状态：设计稿（待评审；未落地任何代码）
基线：commit `bab41b4`
关联文档：[分层解耦重构方案](<2026-11-24-layered-modularization-plan.md>)、[上一轮 App 框架设计](<../superpowers/specs/2026-11-22-exlink-app-framework-design.md>)、[实机流畅度优化](<../performance-optimization.md>)

本文是施工蓝图：上一份文档回答「改什么、按什么顺序」，本文回答「改成什么样、接口长什么样、边界怎么判、错了怎么退」。

---

## 1. 设计目标

| 编号 | 目标 | 可验收的判据 |
|---|---|---|
| G1 | 依赖单向：上层不认识下层的实现细节，下层不反向 include 上层 | 5 条依赖规则可被脚本 grep 校验，违规即构建失败 |
| G2 | 新 App 只写一个目录 + 在 catalog 加一项，框架零改动 | 故意少写一行 → 编译期 `static_assert` 失败；写全 → 菜单自动出现 |
| G3 | 业务逻辑可脱离硬件与 LVGL 测 | `domain/` 单测在 PC 上跑，不链 LVGL、不链 Arduino |
| G4 | 单帧预算不被新增抽象吃掉 | 60fps 场景帧时间不高于基线（`[perf]` 输出对比） |
| G5 | 每批重构可独立编译、可整批回滚 | 每批双绿（`pio run` + `verify.sh`）才提交 |
| G6 | 行为零变化 | 布局检查、数值断言、截图快照与 B0 基线一致 |

### 1.1 非目标（明确不做）

- 不做 RTOS 任务化拆分：60fps 依赖 loopTask 单线程时序（`src/main.cpp:146-163` 的睡眠策略就是为它调的）。
- 不升级 LVGL 9；不做 DMA 刷屏、双缓冲（`docs/performance-optimization.md` 已论证 S3 + TFT_eSPI 不支持）。
- 不做多屏/转场动画：`AppManager` 的 `lv_obj_clean(lv_scr_act())` 单屏模型保留，理由见 ADR-04。
- 不引入异常、RTTI、动态容器扩展；运行期不做堆增长。
- 不给每个 App 强制 view/ctrl 二分（判据见 9.5）。

### 1.2 硬约束

| 约束 | 来源 | 设计含义 |
|---|---|---|
| ESP32-S3 / 16MB Flash / PSRAM 可用 | `platformio.ini` | 资源放 Flash，缓冲放内部 RAM（LVGL 需快速访问） |
| 单核主循环 + 1ms 硬件定时器 + BLE 协议栈任务 | `src/hal/display.cpp:181-183`、`src/main.cpp:132` | 三个执行上下文，跨上下文共享必须显式处理（见 12 节） |
| 屏 320×240 ST7789，80MHz SPI，**无 DMA** | `src/hal/display.cpp:27` | 帧预算的硬上限由 SPI 决定，抽象不能增加一次额外拷贝 |
| LVGL 8.2（`lib/lvgl`），单屏模型 | 现有代码 | 所有 App 坐标基于单屏，抽象不得改变屏幕语义 |
| 固件基线 Flash 8.4% / RAM 18.4% | `docs/performance-optimization.md` | 重构增量预算：RAM +2KB、Flash +2KB 以内 |

---

## 2. 系统概览

### 2.1 上下文图

```
        ┌────────────── 外部世界 ──────────────┐
   USB/串口   BLE 手机     按键×3    触摸     被测电路(ADC/PWM/PCNT/I2C 电位器)
        │        │          │        │              │
   ┌────▼────────▼──────────▼────────▼──────────────▼─────┐
   │                     Exlink 固件                       │
   │  L4 shell → L3 apps → L2 domain/services → L1 drivers │
   │                              → L0 hal/platform        │
   └───────────────────────────┬───────────────────────────┘
                               │ SPI 80MHz
                        ┌──────▼──────┐
                        │ ST7789 320×240 │
                        └─────────────┘
```

### 2.2 三个执行上下文（设计的第一等公民）

| ID | 上下文 | 优先级/来源 | 允许做的事 | 禁止 |
|---|---|---|---|---|
| C1 | `loopTask`（Arduino `loop()`） | FreeRTOS prio 1 | 全部 LVGL 调用、App 生命周期、服务 `tick`、I2C 事务、串口读 | 长阻塞（>5ms）、`delay(500)` 这类等待 |
| C2 | `hw_timer` ISR（1ms） | 中断 | 只调 `lv_tick_inc(1)` | LVGL 其它 API、Serial、malloc、日志 |
| C3 | BLE 协议栈任务（BTC/BTU） | 栈内部 | `onConnect/onDisconnect/onWrite` 回调，只写 ring buffer / atomic | LVGL、`Serial` 直接写、阻塞 |

> 现状问题：`src/app/services/ble_uart_service.cpp:22-27` 的 `onWrite` 在 C3 里直接 `Serial.write()`；`:58` 在 C1 里 `delay(100)`、`:62` `delay(500)`。这两处是既有的时序缺陷（丢帧 + 断连重广播卡半秒），本轮顺带按 12 节方案修掉。

### 2.3 启动时序（目标）

```
setup():
  Serial.begin(115200)
  perf::begin()                         [可选, EXLINK_PERF]
  hal::buzzer::init()
  hal::display::init()                  → panel init → LVGL disp/indev 注册 → 1ms timer
  services::ina.begin()                 非阻塞：I2C 探测一次，失败后台重试
  services::ble_uart.begin()            非阻塞：BLE 栈初始化 + 广播
  nav.start(AppId::Boot)                开机动画进栈（替代 main.cpp:121 的 boot_then_home）

loop() [C1]:
  frame_begin()
  next = lv_timer_handler()             LVGL 渲染 + 输入（含 SPI 阻塞）
  app_begin(); nav.loop(now); app_end() 栈顶 App.onLoop + 服务 tick(now)
  buzzer::tick()
  sleep(min(next,5), ≥1)
  frame_end()
```

`Boot` 是普通 App：`onEnter` 建动画，`Every<2000>` 到点 `nav.replace(AppId::Home)`。`EXLINK_START_DSO` 宏保留，改为 `after boot: nav.push(AppId::Dso)`。

---

## 3. 分层契约

### 3.1 层职责表

| 层 | 目录 | 职责 | 允许依赖 | 禁止依赖 |
|---|---|---|---|---|
| L0 平台 | `src/hal/`、`src/assets/` | 引脚常量、LVGL 驱动注册、显示/触摸/按键/蜂鸣器/ADC 调度、性能计数 | 第三方硬件库、ESP-IDF | `lvgl.h`（仅 `hal/display` 例外）、任何 L1+ |
| L1 驱动 | `src/drivers/` | 单芯片能力封装：PWM 输出、脉冲计数、数字电位器、GPIO、BLE 链路、面板/触摸/按键 | L0 | `lvgl.h`（`panel`/`touch` 自身实现除外）、L2+ |
| L2 领域 | `src/domain/` | 纯计算：单位换算、频率量化、格式化、菜单布局、环形缓冲 | C++ 标准库 | Arduino、LVGL、Wire、任何 driver |
| L2 服务 | `src/services/` | 有状态后台：INA 采样、BLE 桥接 | L0、L1、L2 领域 | LVGL、任何 App |
| L3 应用 | `src/apps/` | 界面 + 交互 + 单 App 状态；每 App 一个目录 | `app.h`、`domain/`、`services/`、`drivers/`、`ui/` | 其它 App、`app_manager.h` |
| L4 外壳 | `src/main.cpp`、`src/shell/`、`src/app_manager.*`、`src/catalog.*` | 组合根、导航、注册表 | 全部 | — |

### 3.2 五条可校验规则

```bash
# tools/check_layers.sh —— PIO 的 pre-script 与 CI 都调用；任一违规 exit 1
R1  违规 = grep -rE '#include\s+"[^"]*apps/' src/apps/ | grep -v 自己目录
R2  违规 = grep -rE '#include\s*<(Arduino|Wire|driver/|esp_)' src/domain/
R3  违规 = grep -rE '#include\s*<lvgl.h>' src/hal/ src/drivers/  # 白名单 display/panel/touch
R4  违规 = grep -rn 'AppManager::instance' src/apps/ src/services/ src/domain/ src/drivers/
R5  违规 = grep -rln '#include\s*<(BLEDevice|BLEServer|BLEUtils|BLE2902)' src/ | grep -v ble_link
```

规则的意义：R1 保证删改一个 App 不会连锁编译另一个；R2 保证 domain 能在 PC 上单测；R3 保证换屏不动业务；R4 保证 App 可脱离导航单测；R5 保证 BLE 栈类型不扩散（现在仿真器为此维护 6 个假头）。

### 3.3 namespace 与命名

| 层 | namespace | 例 |
|---|---|---|
| 平台 | `hal::<module>` | `hal::display::init()`、`hal::pins::PWM_PIN` |
| 驱动 | `drivers::<chip>` | `drivers::pwm::setDuty(50)`、`drivers::digipot::write(0x2C)` |
| 领域 | `domain::<topic>` | `domain::fmt::volt(buf, n, 5.0f)` |
| 服务 | `services::` | `services::ina().sample()` |
| UI 支撑 | `ui::` | `ui::pinBadge(...)`（现为 `ui_common::`，改名可选） |
| 框架 | 全局 | `App`、`AppManager`、`catalog::kAppCatalog` |
| App | 匿名 namespace 内类 + 工厂 | `App& power_app()` |

文件命名统一 `snake_case`：一个模块 = `<name>.h` + `<name>.cpp`，头文件自包含（能单独编译通过）。

### 3.4 include 纪律（降低编译耦合的关键）

- 公开头只 include：`<cstdint>`、`<cstddef>`、自身依赖的**自家接口头**、以及必要的 LVGL（仅 `app.h`、`ui/*`）。
- 任何第三方实现头（`BLEDevice.h`、`INA.h`、`TFT_eSPI.h`、`driver/pcnt.h`）只出现在 `.cpp`。
- 例外清单（可接受）：`src/hal/display.h` 暴露 `TFT_eSPI& tft()`（App 需要直接画？实际上 App 层无一处使用，目标设计直接**删除该访问器**）。

---

## 4. L0 平台层规格

### 4.1 `hal/pins.h`（保留，微调）

现状可用。目标补充分组注释（触摸/按键/蜂鸣器/PWM/ADC/I2C/LED），并**删除重复语义**：`TOUCH_SDA/SCL` 与 `INA_SDA/SCL` 都是 18/21（`src/hal/pins.h:9-10,37-38`），合并为 `I2C_SDA/I2C_SCL` + 两个从设备地址常量，避免后人误以为有两条总线。

```cpp
namespace hal::pins {
constexpr int I2C_SDA = 18, I2C_SCL = 21;      // 触摸与 INA226 共用
constexpr uint8_t ADDR_TOUCH = 0x15, ADDR_INA226 = 0x40, ADDR_DIGIPOT = 0x2F;
...
}
```

### 4.2 `hal/i2c_bus`（新增，P0）

**问题**：`src/app/services/ina_service.cpp:17` 调 `Wire.begin(18,21)`；`src/hal/display.cpp:14` 构造 `CST816T touch(...)`，其库内部同样初始化 Wire。两个 owner 抢同一条总线；谁后 init 谁生效，且失败无人知道。

```cpp
namespace hal::i2c {
Status begin(int sda, int scl, uint32_t hz = 400000);   // 幂等，重复调用返回 Ok
bool   ready();
// 事务封装：负责 beginTransmission/写/endTransmission/requestFrom，失败返回 Status
Status write(uint8_t addr, const uint8_t* data, size_t n);
Status read (uint8_t addr, uint8_t reg, uint8_t* out, size_t n);
Status probe(uint8_t addr);                              // 扫描用，不写寄存器
}
```

约定：所有 I2C 访问走这里；`CST816T` 适配层（`drivers/touch_cst816t`）若无法注入总线，则被包一层并在 `init()` 时由 `i2c::begin()` 先完成初始化。

### 4.3 `hal/display`（瘦身）

现状 `src/hal/display.cpp` 一个文件干四件事：TFT 实例与 flush（35-49）、触摸坐标映射（51-65）、三向键扫描与长按事件（67-…）、LVGL 驱动注册与 1ms tick（…-184）。目标：

```cpp
namespace hal::display {
Status init();                    // 调 panel/touch/keys 的 init，注册 LVGL disp+indev，起 1ms tick
LVGL 相关：lv_disp_t* disp(); void tick();   // tick 由 hw_timer ISR 调，只做 lv_tick_inc(1)
constexpr uint32_t W = 320, H = 240;
}
```

- flush 缓冲 40 行（25.6KB 静态）留在 `drivers/panel_st7789.cpp`，`LV_COLOR_16_SWAP=0` + `pushColors(..., true)` 的字节序决策原样保留（`display.cpp:41-45` 的理由必须写进代码注释，否则后人一改就花屏）。
- 触摸坐标映射公式（`display.cpp:62-63`：`x = tp.y; y = H - tp.x`）迁入 `drivers/touch_cst816t`，附校准数据注释。
- 按键长按 → 自定义事件码的发送逻辑迁入 `drivers/keys`，事件码定义迁到 `hal/input_events.h`。

### 4.4 `hal/input_events.h`（新增，P0，消除反向依赖）

**问题**：`src/hal/display.cpp:7` include `../app/app_manager.h`，只为拿 `EXLINK_EVENT_BACK_LONGPRESS` —— L0 反向依赖 L4，是当前最刺眼的一条。

```cpp
// src/hal/input_events.h
#pragma once
#include <lvgl.h>
#define EXLINK_EVENT_BACK_LONGPRESS ((lv_event_code_t)(_LV_EVENT_LAST + 1))
```

`app_manager.h` 改为 include 此头（兼容旧引用）。

### 4.5 `hal/adc_stream`（保留 + 语义修正）

现状（`src/hal/adc_stream.cpp`）：环形缓冲 1024 点，`poll_batch` 每帧采 N 点，`fetch` 取走。两个问题：`start(pin, hz)` 的 `hz` 参数被忽略（始终分批模式），`fetch` 语义是"取走即丢弃"（消费型），而 DSO 每帧只取 16 点却把 `count=64` 传进去。

目标签名不变，补语义文档与断言：

```cpp
namespace hal::adc {
constexpr int kBufLen = 1024;
Status start(int pin, uint32_t sample_hz);  // sample_hz 仅记录，用于 perf 显示
void   stop();
void   poll_batch(int pin, int batch);      // 每帧允许的最大阻塞点，batch≤32
int    available();
int    fetch(uint16_t* out, int count);     // 消费型：读走的最旧 count 点
uint32_t overruns();                        // 写覆盖读的累计次数（诊断用）
}
```

### 4.6 `hal/buzzer`、`hal/perf`（保留）

- `buzzer`：`beep(ms)` + `tick()` 非阻塞（`buzzer.cpp:20` 注释已说明理由），不变。
- `perf`：`frame_begin/end`、`app_begin/end`、`spi_begin/end`、`report()` 保留；新增 `perf::mark(const char* tag)` 可选打点，便于定位单 App 卡顿。默认关闭（`EXLINK_PERF`）。

---

## 5. L1 驱动层规格

### 5.1 能力映射表（现状散落点 → 目标模块）

| 硬件能力 | 现状调用点 | 目标模块 | 是否需要接口抽象 |
|---|---|---|---|
| LEDC PWM 输出 | `tool_apps.cpp:71,78,87,88`（`ledcAttachChannel/ledcWriteChannel`） | `drivers/pwm_out` | 否（命名空间函数 + sim 替身） |
| PCNT 脉冲计数 | `tool_apps.cpp:505,542-577`（`pcnt_config_t/pcnt_get_counter_value`） | `drivers/pulse_counter` | 否 |
| MCP4017 数字电位器 | `power_app.cpp:151-154`（`Wire.write` @0x2F） | `drivers/digipot` | 否 |
| 状态 LED | `power_app.cpp:23`（`digitalWrite`） | `drivers/gpio_out` | 否 |
| BLE 串口链路 | `ble_uart_service.cpp` 全文（继承 BLE 回调类） | `drivers/ble_link` | **是**（PIMPL 隔离 BLE 栈） |
| 面板刷屏 | `hal/display.cpp:35-49` | `drivers/panel_st7789` | 否 |
| 触摸 | `hal/display.cpp:51-65` | `drivers/touch_cst816t` | 否 |
| 三向键 | `hal/display.cpp:67-…` | `drivers/keys` | 否 |
| ADC | `hal/adc_stream.cpp` | 保留在 `hal`（本身已是调度层） | 否 |

> 抽象原则：**只有存在第二实现（仿真替身）或需要隔离第三方类型时才加接口**。PWM/PCNT/电位器在仿真里就是替身函数（`sim/sdl/shim/sim_ledc.cpp`、`sim_pcnt.cpp`、`shim_wire.cpp`），继续用链接期替换，不引入虚函数。

### 5.2 `drivers/pwm_out`

```cpp
namespace drivers::pwm_out {
Status attach(int pin, uint32_t hz, uint8_t res_bits);  // 失败=LEDC 通道占用
Status setDuty(uint8_t percent);                        // 0..100，内部按 res 换算
void   stop();                                          // 占空比 0 + detach（可选）
uint32_t actualHz();                                    // 实测/回读，用于 UI 显示与自检
}
```

约束：单一通道（`hal::pins::PWM_CH`）；`attach` 幂等（同参数重复调用不重配置）；`stop()` 必须在 App `onExit` 调用（`tool_apps.cpp:71` 现在的行为）。

### 5.3 `drivers/pulse_counter`

```cpp
namespace drivers::pulse_counter {
Status begin(int pin);                     // PCNT_UNIT_0 / CHANNEL_0，上升沿计数
Status readAndReset(int16_t* out);         // 原子读+清零，避免两次读数间丢脉冲
void   pause();                            // App onExit
}
```

PCNT 硬件 16 位：1kHz 信号在 125ms 窗口内 125 计数，安全；>260kHz 会溢出。溢出检测放 `domain/freq_measure`（用 `int16_t` 负值判定回绕），驱动层不做。

### 5.4 `drivers/digipot`

```cpp
namespace drivers::digipot {
Status write(uint8_t value);   // MCP4017 0x00..0x7F
uint8_t last();                 // 软镜像，供 UI 显示（修 potValue_ 不一致，见 5.5）
constexpr uint8_t kPreset11V = 0x10, kPreset5V = 0x2C, kPreset3V3 = 0x56;
}
```

### 5.5 已发现的真实缺陷（设计必须覆盖）

`src/app/apps/power_app.cpp:180` 的 `uint8_t potValue_ = 0x10;` 只在 `digipotInc/Dec` 里更新；三个预设按钮（`:164-166`）直接 `digipotWrite(0x10/0x2C/0x56)`，**不更新 `potValue_`**。于是用户点过 5V 预设后再按 `+`，写出的值从 0x11 开始 —— 电位器实际输出与软件认知错位。

修法（B4b 批次内）：`potValue_` 删除，改由 `drivers::digipot::last()` 单一真相源；所有写入路径（预设/加减）都走 `digipot::setTarget()`。

### 5.6 `drivers/ble_link`（PIMPL 隔离）

```cpp
// ble_link.h —— 不出现任何 BLE 栈类型
namespace drivers::ble_link {
struct Callbacks {
    void* ctx = nullptr;
    void (*on_connect)(void* ctx);
    void (*on_disconnect)(void* ctx);
    void (*on_rx)(void* ctx, const uint8_t* data, size_t n);  // C3 上下文！
};
Status begin(const char* device_name, Callbacks cb);
Status notify(const uint8_t* data, size_t n);   // 未连接返回 NotReady
bool   connected();
void   restartAdvertising();
}
```

- 唯一 include `<BLEDevice.h>` 等的 TU 是 `ble_link.cpp`；仿真器用一个 40 行的假实现顶替，`sim/sdl/shim/` 下 6 个 BLE 假头可删。
- `on_rx` 在 C3 上下文执行，**只允许写 SPSC ring buffer**（见 12.3）。
- UUID 常量移入 `ble_link.cpp`（现状在 `ble_uart_service.cpp:5-7`）。

### 5.7 `drivers/panel_st7789` / `touch_cst816t` / `keys`

```cpp
namespace drivers::panel { Status init(); void flush(const lv_area_t*, lv_color_t*); }
namespace drivers::touch { Status init(); struct Point { uint16_t x, y; }; bool read(Point*); }
namespace drivers::keys  {
enum class Id : uint8_t { Right, Left, Push };
struct Event { Id id; bool pressed; uint32_t held_ms; };
bool poll(Event* ev);            // 边沿检测 + 长按判定，由 LVGL indev read_cb 每 8ms 调用
constexpr uint32_t kLongPressMs = 300;   // hal::pins::LONG_PRESS_MS 迁入
}
```

`keys::poll` 保留现有语义（边沿才发键值 + 短鸣，`display.cpp:94-96` 的注释理由必须随迁），长按 PUSH 发 `EXLINK_EVENT_BACK_LONGPRESS`。发送方是 `hal/display` 的 keypad `read_cb`（因为它持有 `lv_indev`），`drivers/keys` 只负责状态机。

---

## 6. L2 领域层规格（纯 C++，可 host 单测）

### 6.1 `domain/units.h`

```cpp
namespace domain {
struct Sample { float volt, amp, watt; };        // 基本单位：V / A / W
constexpr float kAdcRefV = 3.3f, kAdcFullScale = 4095.0f;
inline float adcToVolt(uint16_t raw) { return raw / kAdcFullScale * kAdcRefV; }
}
```

### 6.2 `domain/ina_sample.h` + `ina_convert.h`

```cpp
struct InaSample { float volt = 0, amp = 0, watt = 0, mAh = 0; bool valid = false; };

// 换算与积分（纯函数，可测）
InaSample inaConvert(uint64_t bus_mV, int64_t shunt_uA, uint32_t dt_ms);
float     inaAccumulateCharge(float mAh_prev, float amp, uint32_t dt_ms);  // mAh += A*h
```

对应现状 `ina_service.cpp:71-86` 的三处细节必须原样保留语义：

1. `cur = INA.getBusMicroAmps()/5000`（库的换算常数），`cur > 20000` 视为溢出置 0（`:73-74`）；
2. 显示阈值 `v > 10 → "%.2f" else "%.3f"`（`:80-82`）→ 迁到 `domain::fmt`；
3. `mahAcc_ += cur` 假定周期恒定 100ms（`:84-85`）→ 改为 `dt_ms` 显式传入，**这是精度修正，需在验收里对比 30 分钟积分漂移**。

### 6.3 `domain/freq_measure.h`

```cpp
struct FreqResult { uint32_t hz; bool overflow; };
class FreqMeasurer {
public:
    // raw: PCNT 在 dt_ms 窗口内的计数（int16 回绕按有符号处理）
    FreqResult update(int16_t raw, uint32_t dt_ms);
};
```

现状 `tool_apps.cpp:545-558` 的 `count * 8`（125ms 窗口 ×8 = 1s 基准）。目标公式：`hz = raw * (1000 / dt_ms)`，`dt_ms` 用实测（`millis()` 差值），不写死 8；溢出判定 `raw < 0`。

### 6.4 `domain/fmt.h`

```cpp
namespace domain::fmt {
const char* volt(char* buf, size_t n, float v);   // v>10 → "%.2f" 否则 "%.3f"
const char* amp (char* buf, size_t n, float a);
const char* watt(char* buf, size_t n, float w);
const char* mAh (char* buf, size_t n, float m);
const char* hz  (char* buf, size_t n, uint32_t hz);
}
```

缓冲区由调用方提供（App 成员或栈上 `char[16]`），领域层不持静态缓冲 —— 保证可重入、可并发测。

### 6.5 `domain/menu_model.h`

```cpp
struct MenuEntry { uint8_t app_index; const char* label; };  // app_index 指向 catalog
struct MenuLayout { int cols, cell_w, cell_h, col_step, row_step, panel_x, panel_y, panel_w, panel_h; };
constexpr MenuLayout kMenuLayout{3, 88, 76, 92, 78, 20, 4, 280, 236};

int  menuCount(const AppEntry* catalog, size_t n);            // 过滤 Home/Boot/隐藏
bool menuCellPos(const MenuLayout&, int idx, int* x, int* y); // 纯函数，可测
```

现状这些常数散在 `home_app.cpp:53-62`，`kMenu` 10 项与 `kTargets` 10 项靠下标对齐（`:40-47`）。目标：布局常数进 domain，菜单项来自 catalog，下标对齐由 `static_assert` 保证。

### 6.6 `domain/ring.h`（SPSC 无锁环）

```cpp
template <typename T, size_t N>
class SpscRing {           // 单生产者单消费者；N 必须为 2 的幂
public:
    bool push(const T& v);  // 满则丢弃并置 overflow 标志
    bool pop(T* out);
    size_t size() const;
    uint32_t dropped() const;
private:
    T buf_[N]{};
    std::atomic<size_t> head_{0}, tail_{0};   // 只在这两个索引上做原子
};
```

用于 C3→C1 的 BLE 接收数据、C1 内部的串口行缓冲。

---

## 7. L2 服务层规格

### 7.1 `services/ina`

```cpp
class InaService : public BackgroundService {
public:
    Status begin() override;                  // 非阻塞：i2c::begin + probe 一次
    void   tick(uint32_t now_ms) override;    // 未上线：每 3s 重试；上线：Every<100>
    const InaSample& sample() const;
    void   setSampling(bool on);              // 功率页进入/离开
    bool   present() const;
private:
    Status probe(); void configure(); void sampleOnce(uint32_t now_ms);
    InaSample data_{}; uint32_t last_probe_ms_ = 0, last_sample_ms_ = 0;
    uint8_t dev_ = 0; bool sampling_ = true;
    static constexpr uint32_t kRetryMs = 3000, kSampleMs = 100;
};
```

- 依赖：`hal/i2c`、`domain/ina_convert`。**不 include `Wire.h`**（现状 `ina_service.cpp:3` 直接 include）。
- `INA.h` 只出现在 `.cpp`。
- 采样周期 100ms 的理由（INA226 转换 8.2ms）随代码迁移注释，不得丢失。

### 7.2 `services/ble_uart`（本轮重点重写）

```cpp
class BleUartService : public BackgroundService {
public:
    Status begin() override;
    void   tick(uint32_t now_ms) override;
    void   setBaud(uint32_t baud);            // 只切硬件串口，不碰 BLE
    uint32_t baud() const;
    struct Sink { void* ctx; void (*fn)(void* ctx, const char* line); };
    void setSink(Sink s);                     // ctx 让 App 无需手动清空
    bool connected() const;
private:
    void   pumpRx(uint32_t now_ms);           // C1：从 ring 取 BLE 收到的字节 → 串口
    void   pumpTx(uint32_t now_ms);           // C1：串口行 → notify + sink
    SpscRing<uint8_t, 512> rx_;               // C3 生产者
    char   line_[128]{}; size_t line_len_ = 0;
    uint32_t last_readvertise_ms_ = 0;
};
```

**必须修掉的三处**：

1. `ble_uart_service.cpp:58` `delay(100)` —— 每收到一行就阻塞 100ms，直接打穿帧预算。改为 `notify` 后立即返回，发送节奏由 `pumpTx` 的每帧上限（如 2 行）控制。
2. `:62` `delay(500)` —— 断连重广播阻塞半秒。改为 `Every<500>` 状态机。
3. `:22-27` `onWrite` 在 C3 直接 `Serial.write` —— 改为写 `rx_` 环，C1 的 `pumpRx` 落地。

另：`:54` 的 `Serial.readStringUntil('\n')` 是阻塞式 + `String` 动态分配，改为定长 `line_[128]` 逐字节组装（超长截断并计数）。

### 7.3 串口归属（新增 `hal/serial_port`）

`Serial` 现在被两方抢：`UartApp::onLoop`（`tool_apps.cpp:229-236`，工具串口回显）和 `BleUartService::tick`（桥接透传）。两者同时"运行"时，谁先读到谁消费。

```cpp
namespace hal::serial {
Status begin(uint32_t baud);
void   setBaud(uint32_t baud);
int    read(uint8_t* buf, int max);      // 非阻塞
int    write(const uint8_t* buf, int n);
size_t available();
}
```

上层由 **`SerialRouter`**（`services/serial_router`，一个 enum + 一个互斥计数）决定当前模式：`Mode::Tool`（UART App 打开时）或 `Mode::BleBridge`（BLE 服务常驻）。UART App 的 `running_` 与 BLE 桥接不能同时为真 —— 打开工具串口时 `ble.setSink({})` 暂停回显，反之亦然。这是本轮唯一涉及"行为判定"的设计，需 D6 确认。

---

## 8. UI 支撑层

`src/ui/ui_common.*` 保留职责（`buildTopBar` 暂无人调用、`pinBadge` 两个重载、`rowHint`）。目标：

- 把 `font_of(int size)`（`ui_common.cpp:6`）与三处 `static lv_style_t` 初始化收敛为 `ui::theme`，避免每个 App 各写一份 `static lv_style_t btnStyle`（现状在 `power_app.cpp:113-121`、`tool_apps.cpp:51,211,294` 重复 4 次）。
- `ui::pinBadge` / `ui::rowHint` 签名不变（`ui_common.h:49-61`），只改 namespace。
- **不引入**"组件库/主题引擎"：只有 4 个 App 用按钮，抽一个 `ui::button(x,y,w,h,text,cb)` 足够。

---

## 9. 应用框架

### 9.1 `app.h`

```cpp
class App {
public:
    virtual const char* label() const = 0;      // 菜单文字（原 name()）
    virtual void onEnter() = 0;                 // 建界面（屏幕已被 clean）
    virtual void onExit()  {}                   // 删 timer、停驱动、清 sink
    virtual void onLoop(uint32_t now_ms) {}     // 每帧
    virtual ~App() = default;
};

class BackgroundService {
public:
    virtual Status begin() = 0;
    virtual void   tick(uint32_t now_ms) = 0;
    virtual ~BackgroundService() = default;
};

class Navigator {
public:
    virtual void push(AppId) = 0;
    virtual void replace(AppId) = 0;
    virtual void pop() = 0;
    virtual bool atRoot() const = 0;
    virtual ~Navigator() = default;
};

struct AppContext {
    Navigator& nav;
    services::InaService& ina;       // 只放已存在的服务，不预埋
    services::BleUartService& ble;
};
```

**不引入** `onPause/onResume`：`push` 时旧屏被 `lv_obj_clean` 销毁，语义等价于退出；引入暂停态只会让"谁负责恢复"变成新问题（ADR-05）。

### 9.2 `catalog`

```cpp
enum class AppId : uint8_t {
    Boot, Home, PinMap, DcPower, Voltmeter, Pwm, Uart, I2cScan, Dso, Freq, Wireless, DeviceInfo, COUNT
};
struct AppEntry { AppId id; const char* label; const lv_img_dsc_t* icon; App& (*factory)(); };
extern const AppEntry kAppCatalog[];
extern const size_t   kAppCatalogSize;
```

```cpp
// catalog.cpp
const AppEntry kAppCatalog[] = { /* 按枚举顺序，一项不少 */ };
const size_t kAppCatalogSize = sizeof(kAppCatalog)/sizeof(kAppCatalog[0]);
static_assert(kAppCatalogSize == (size_t)AppId::COUNT, "catalog 与 AppId 数量不一致");
// 每个 id 只能出现一次：用手写 switch 或 index 映射校验
constexpr bool idsAreSequential() { /* id == 下标 */ }
static_assert(idsAreSequential(), "catalog 顺序必须与 AppId 一致");
```

`AppManager` 持 `const AppEntry* byId(AppId)`，`push` 用 id 查表 → `factory()` 得到单例。

### 9.3 `AppManager`（职责收敛）

保留：栈、屏幕 clean、`onEnter/onExit` 调用、手势与长按绑定、服务 tick。
迁出：`EXLINK_EVENT_BACK_LONGPRESS` 定义（→ `hal/input_events.h`）、菜单构建（→ home App）、开机动画（→ boot App）。

```cpp
class AppManager : public Navigator {
public:
    static AppManager& instance();
    void attachService(BackgroundService*);       // 原 registerService
    void start(AppId root);
    void loop(uint32_t now_ms);
    // Navigator
    void push(AppId) override; void replace(AppId) override; void pop() override;
    bool atRoot() const override;
private:
    void show(App& app);                          // clean + onEnter + bind gestures
    std::vector<App*> stack_;                     // 固定容量 4 的静态数组更稳（见 14.2）
    std::vector<BackgroundService*> services_;
    bool gestures_bound_ = false;
};
```

`replace` 语义：`onExit` 当前 → 弹栈 → 压入新 App（栈深不变）。`Boot` 用它换 `Home`，保证栈底永远是 `Home`。

### 9.4 返回与手势（行为不变，逻辑搬家）

三条硬经验必须原样保留，且注释随代码走：

1. 屏幕级回调只挂一次（`app_manager.cpp:52-56`）—— 否则进出 N 次后一次滑动连 pop N 层。
2. 手势识别后必须 `lv_indev_wait_release()`（`:78-85`）—— 否则抬手时 LVGL 补发 CLICKED，滑一下就进 App。
3. `pop` 后必须重新 `bubble_events`（`:107-110`）—— 否则回主菜单后手势失效。

目标：这三段收敛进 `nav_gestures.cpp`（`EnableSwipeBack()` + `BubbleEvents()` + `ConsumeGesture()`），`AppManager` 只调用。

### 9.5 view/ctrl 拆分判据

**判据**：view 层能否写出不含 `lv_` 的有意义函数。能 → 拆；不能 → 不拆。

| App | 拆 | 理由 |
|---|---|---|
| dso | ✅ `dso_app` + `dso_view` | 采样统计（max/min/vpp）是纯计算，可测 |
| freq | ✅ `freq_app` + `freq_view` | 量化公式在 domain，view 只显示 |
| power | ✅ `power_app` + `power_view` | 三行数值 + 两图表的构建可分离 |
| pinmap/i2c_scan/uart/pwm/wireless | ❌ | 界面即逻辑，拆了只多一层转发 |

---

## 10. App 规格表

| AppId | 类/工厂 | label | 依赖 | onEnter 副作用 | onExit 副作用 | 每帧工作 | 节流 |
|---|---|---|---|---|---|---|---|
| Boot | `BootApp` | — | ui | 建 3 元素动画 + timeline | `lv_anim_del` | — | `Every<2000>` → `replace(Home)` |
| Home | `HomeApp` | — | catalog、`domain/menu_model` | 建格子 + group | 删 group | — | — |
| PinMap | `PinMapApp` | "Pin Map" | ui | 静态图 | — | — | — |
| DcPower | `PowerApp` | "DC POWER" | `services::ina`、`drivers::digipot`、`drivers::gpio_out` | `ina.setSampling(true)`、LED 关 | `ina.setSampling(false)`、删 group | 读 `ina.sample()` → 3 标签 + 2 图表 | 服务侧 100ms |
| Voltmeter | 复用 `PowerApp` | "Voltmeter" | 同上 | 同上 | 同上 | 同上 | 同上（D1：本轮保持复用） |
| Pwm | `PwmApp` | "PWM OUT" | `drivers::pwm_out` | 读输入框，attach | `pwm_out::stop()` | 仅输入态判定 | 变化才写 |
| Uart | `UartApp` | "UART" | `hal/serial`、`services::serial_router` | 建 textarea | 释放串口模式 | 读行 → textarea | 每帧 ≤2 行 |
| I2cScan | `I2cApp` | "I2C SCAN" | `hal/i2c` | 建按钮 | — | — | 事件驱动 |
| Dso | `DsoApp` | "Simple DSO" | `hal/adc`、`domain/units` | `adc::start(ADC_PIN_B, 20k)` | `adc::stop()` | `poll_batch(16)`；每 2 帧画图 | `kDrawEveryNFrames=2` |
| Freq | `FreqApp` | "FRE Count" | `drivers::pulse_counter`、`domain/freq_measure` | `pulse_counter::begin(PWM_PIN)` | `pause()` | `readAndReset` → 显示 | 125ms |
| Wireless | `WirelessApp` | "BLE UART" | `services::ble_uart` | `setSink({this, sink_cb})` | `setSink({})` | — | 事件驱动 |

**关于复用的两条槽位**（D1）：`Voltmeter` 与 `DeviceInfo` 目前指向 `power_app()` 与 `pinmap_app()` 的同一实例（`home_app.cpp:47`）。本轮保持"两个条目指同一工厂"，因为 `App` 单例语义是"同时只有一个实例在栈里"，行为不变；`label()` 由条目提供，标题与菜单一致。参数化启动（`LaunchArg{mode}`）列为 P2。

---

## 11. 外壳

### 11.1 `main.cpp` 目标 ≤60 行

```cpp
void setup() {
    hal::display::init();
    hal::i2c::begin(hal::pins::I2C_SDA, hal::pins::I2C_SCL);
    hal::buzzer::init();
    AppManager& nav = AppManager::instance();
    nav.attachService(&services::ina());
    nav.attachService(&services::ble_uart());
    services::ina().begin();
    services::ble_uart().begin();
    nav.start(AppId::Boot);
}

void loop() {
    uint32_t next = lv_timer_handler();
    AppManager::instance().loop(millis());
    hal::buzzer::tick();
    delay(constrain(next, 1, 5));
}
```

perf 埋点在 `AppManager::loop` 与 `hal::display::flush` 内部完成，`main.cpp` 不再出现计时调用。

### 11.2 `shell/boot_app`

`src/main.cpp:24-104` 的 3 条动画 + timeline 原样迁入，改为 `App`：

```cpp
class BootApp : public App {
    const char* label() const override { return "BOOT"; }
    void onEnter() override;      // 建 img/line/logo + lv_anim_timeline
    void onExit() override;       // lv_anim_timeline_del
    void onLoop(uint32_t now) override;  // Every<2000> → ctx.nav.replace(AppId::Home)
};
```

`EXLINK_START_DSO` 宏保留，在 `replace(Home)` 后追加 `push(AppId::Dso)`。

---

## 12. 并发、中断与临界区

### 12.1 共享数据清单

| 数据 | 写者 | 读者 | 现状风险 | 目标机制 |
|---|---|---|---|---|
| `lv_tick` 计数 | C2 ISR | C1 | 库内部原子 | 保持 `lv_tick_inc(1)` |
| BLE 连接状态 | C3 | C1 | 普通 `bool` 跨任务（`:15,19` vs `:53`） | `std::atomic<bool>` |
| BLE 收到的字节 | C3 | C1 | 现在 C3 直接写 `Serial`（`:25`） | `SpscRing<uint8_t,512>` |
| 串口接收 | C1 | C1 | 两个消费者抢（UART App / BLE 服务） | `SerialRouter` 模式互斥 |
| INA 采样结果 | C1 | C1 | 无并发 | 无 |
| App 栈 | C1 | C1 | 无并发 | 无 |

### 12.2 规则

1. ISR（C2）只允许 `lv_tick_inc`；不得碰串口、不得分配、不得日志。
2. 跨上下文共享只用 `std::atomic`（≤32 位）或 `SpscRing`；**不用互斥锁**（C1 不能阻塞等 C3）。
3. `volatile` 不是同步手段 —— 需要内存序时用 atomic。
4. C1 里单次阻塞上限 5ms（`main.cpp:161-163` 的睡眠策略已按此设计）；`delay(100/500)` 一律清除。

### 12.3 时序（BLE 收到一行）

```
C3 onWrite(bytes)                 C1 loop
  ├─ rx_.push(bytes...) ──────┐
  └─ return                   │
                              ├─ ble.tick(now)
                              │    ├─ pumpRx: rx_.pop() → hal::serial::write()
                              │    └─ pumpTx: serial 行 → link::notify() + sink(line)
                              └─ 其他 App onLoop
```

---

## 13. 错误处理与降级矩阵

无异常；统一 `enum class Status : uint8_t { Ok, NotReady, NoDevice, Busy, Overflow, Timeout }`。

| 条件 | 检测点 | 行为 | 用户可见 |
|---|---|---|---|
| INA226 不在线 | `ina.probe()` 失败 | `valid=false`，每 3s 重试 | 功率页显示 `-` |
| I2C 事务 NACK | `hal::i2c::write/read` 返回非 Ok | 本次跳过；连续 3 次失败 → 服务置未就绪 | 数值停更 |
| ADC 采样饱和 | `raw >= 4095` | 标记 `sat`，仍画 | vpp 显示 `OVR` |
| PCNT 回绕 | `raw < 0` | 按上界估算并标 `overflow` | 显示 `>X` |
| BLE 初始化失败 | `ble_link::begin` 非 Ok | 服务降级为"仅串口工具"，不重试 | 无线页显示 `BLE off` |
| 串口被工具占用时 BLE 桥接请求 | `SerialRouter` 模式冲突 | 拒绝切换并返回 `Busy` | 无线页提示 `UART busy` |
| LVGL 内存不足 | `lv_mem_monitor` | perf 打印 used/max_used | 无 |
| 长按/手势误触 | `wait_release` 已覆盖 | — | — |

---

## 14. 资源预算

### 14.1 RAM（静态，目标增量 ≤2KB）

| 项 | 现状 | 目标 | 差 |
|---|---|---|---|
| LVGL 绘制缓冲 | 25.6KB（`display.cpp:28`） | 同 | 0 |
| ADC 环形缓冲 | 2KB（`adc_stream.cpp`） | 同 | 0 |
| catalog 表 | 10×12B（头文件内） | 12×12B + size | +24B |
| InaSample | 4×12+16+1 ≈ 65B | 4×4+1 = 17B | **−48B** |
| BLE rx ring | 无 | 512B | +512B |
| 行缓冲 `line_[128]` | `String` 动态 | 128B 静态 | +128B（但去掉了堆碎片） |
| App 状态 | ~200B | ~200B | 0 |
| **合计** | | | **约 +0.6KB** |

### 14.2 栈与栈深度

`AppManager::stack_` 用 `std::vector` 会走堆；改为 `App* stack_[4]` + `uint8_t depth_`（深度上限 4：Boot→Home→App→子页）。超出返回 `false` 并日志，不崩溃。

### 14.3 帧预算（16.67ms @60fps）

| 阶段 | 基线（perf 实测） | 目标 |
|---|---|---|
| LVGL 渲染（不含 SPI） | ~9.12ms | 同 |
| SPI flush（40 行/次） | 2.56ms | 同 |
| `AppManager::loop`（App + 服务） | 1.03ms | ≤1.1ms |
| 睡眠 | 余量 | 同 |
| **说明** | DSO 页由 `kDrawEveryNFrames=2` 摊薄到约 42fps | 同 |

新增抽象不引入额外像素拷贝：`drivers::panel::flush` 直接消费 LVGL 的 `lv_color_t*`，不做中间缓冲。

### 14.4 Flash

拆文件不增加代码量；PIMPL 与 inline 减少重复符号，预期持平或略降。门禁：`pio run` 输出体积与 B0 基线差 <1%。

---

## 15. 构建系统

### 15.1 三目标

| 目标 | 入口 | 源 | 用途 |
|---|---|---|---|
| firmware | `pio run` | `src/**` + `lib/**` | 上板 |
| sim | `bash sim/sdl/build.sh` | `src/**`（除 `main.cpp`）+ `sim/sdl/**` | 端到端回归 |
| host test | `bash tests/host/run.sh` | `src/domain/**` + `tests/host/**` | 纯逻辑单测 |

### 15.2 源文件发现（消除手工清单）

现状 `sim/sdl/build.sh:122-137` 硬编码 11 个文件，拆目录必漏。目标：

```bash
mapfile -t SRC_LIST < <(find "$ROOT/src" -name '*.cpp' ! -name 'main.cpp' | sort)
```

固件侧 PIO 默认递归 `src/`，无需改动；`lib/INA-master` 仍由 PIO 的 lib 机制处理，sim 侧保留显式一行。

### 15.3 依赖检查接入

`platformio.ini` 加：

```ini
extra_scripts = pre:tools/check_layers.py
```

脚本调用 `tools/check_layers.sh`，违规即 `Import("env").Exit(1)`。sim 的 `build.sh` 在开头同样调用一次。

---

## 16. 测试设计

### 16.1 host 单测（新增，`tests/host/`）

| ID | 用例 | 断言 |
|---|---|---|
| U01 | `fmt::volt` 三个区间 | `5.0→"5.000"`、`12.345→"12.35"`、`0.001→"0.001"` |
| U02 | `inaConvert` 换算 | 已知 mV/μA → V/A/W 与手算一致 |
| U03 | `inaAccumulateCharge` 1A×1h | `≈1000 mAh`，累加 30 分钟漂移 <0.1% |
| U04 | `FreqMeasurer` 125ms/1000 计数 | `hz=8000`（沿用 ×8 语义）；`dt=250ms` 时 `hz=4000` |
| U05 | `FreqMeasurer` 负计数 | `overflow=true`，不返回负频率 |
| U06 | `menuCount` 过滤 | Home/Boot 不计入；返回 10 |
| U07 | `menuCellPos` 第 0/9 项 | 坐标与 `home_app.cpp:53-62` 常数一致 |
| U08 | `SpscRing` 满/空/丢弃计数 | 满时 `push=false`、`dropped()==1` |
| U09 | `adcToVolt(4095)` | `3.3f` |

### 16.2 sim 端到端（沿用 `sim/sdl/verify.sh`，251 行 / 23 项）

新增 3 项：
- 菜单项数 == `menuCount(catalog)`；
- 逐项 `push` 后 `pop`，屏幕回调数恒为 2（现有一项只覆盖 3 轮，扩展到全部 10 项）；
- BLE 断连重广播不再有 500ms 卡顿：连续 5 帧的 `frame` 时间 `<25ms`（现在会有一帧 ≥500ms）。

### 16.3 上板冒烟（人工，沿用）

主菜单渲染 → 每图标进 App → 返回 → PWM 输出实测（示波器看频率/占空）→ BLE 手机连接收发 → DSO 波形 → INA 读数 → 数字电位器三档预设 + 加减一致性（覆盖 5.5 的缺陷）。

---

## 17. 编码规范

1. 文件 `snake_case`；一个模块一对 `.h/.cpp`；头文件自包含。
2. 公开头不 include 第三方实现头（3.4）。
3. 禁止在 `loop` 路径 `new/malloc/std::string`；动态分配只允许在 `begin()` 一次性。
4. App 单例只用函数内 `static`（现有模式），不新增全局对象构造顺序依赖。
5. 注释只写"为什么"（现有代码的优秀传统：`display.cpp:24-26`、`app_manager.cpp:78-85`），不写"做什么"。
6. 常量集中：引脚/地址在 `hal/pins.h`，时序参数在各模块 `constexpr`，禁止魔法数（现状 `count*8`、`5000`、`8244` 要各自落到 domain 或 driver 的命名常量）。
7. 不改无关格式：一次提交只做一件事（迁移批次纪律）。

---

## 18. 迁移映射

| 现有位置 | 目标 | 批次 |
|---|---|---|
| `src/main_png.c`（7425 行） | `src/assets/images.c` | B1 |
| `src/ui.h` | `src/assets/images.h` | B1 |
| `sim/sdl/build.sh:122-137` | `find` 自动发现 | B1 |
| `test/main.cpp`、`test/IIC扫描.cpp` | `.archive/`（不参与构建） | B1 |
| `tool_apps.cpp:22-159` PwmApp | `apps/pwm/pwm_app.cpp` | B2 |
| `tool_apps.cpp:170-256` UartApp | `apps/uart/uart_app.cpp` | B2 |
| `tool_apps.cpp:267-347` I2cApp | `apps/i2c_scan/i2c_app.cpp` | B2 |
| `tool_apps.cpp:375-494` DsoApp | `apps/dso/{dso_app.cpp,dso_view.cpp}` | B2 |
| `tool_apps.cpp:508-582` FreqApp | `apps/freq/{freq_app.cpp,freq_view.cpp}` | B2 |
| `tool_apps.cpp:594-665` WirelessApp | `apps/wireless/wireless_app.cpp` | B2 |
| `app_registry.h:12-22` | `catalog.cpp` + `catalog.h`（enum + extern） | B3 |
| `home_app.cpp:25-49` | `domain/menu_model` + home 遍历 catalog | B3 |
| `home_app.cpp:196` 等 `AppManager::instance().push` | `ctx.nav.push(AppId::X)` | B3 |
| `main.cpp:24-104` | `shell/boot_app.cpp` | B6 |
| `main.cpp:106-130` | 组合根 20 行 | B6 |
| `tool_apps.cpp:71,78,87,88` | `drivers/pwm_out` | B4a |
| `tool_apps.cpp:505,542-577` | `drivers/pulse_counter` + `domain/freq_measure` | B4a |
| `power_app.cpp:152-154,174-176,186` | `drivers/digipot`（单一真相源） | B4b |
| `power_app.cpp:23` | `drivers/gpio_out` | B4b |
| `ble_uart_service.*` BLE 类型 | `drivers/ble_link`（PIMPL） | B4c |
| `ina_service.cpp:71-86` | `domain/ina_convert` + `domain/fmt` | B5 |
| `ina_service.h:17-23` | `domain/ina_sample.h` | B5 |
| `ina_service.cpp:17` `Wire.begin` | `hal/i2c` | B4b |
| `display.cpp:7` 反向 include | `hal/input_events.h` | B3（顺带） |
| `display.cpp:35-65,67-…` | `drivers/{panel,touch,keys}` | B4a |

---

## 19. 架构决策记录（ADR）

**ADR-01 用命名空间函数而非虚接口实现硬件抽象**
决策：PWM/PCNT/电位器/GPIO 用 `drivers::xxx::func()`，不给虚基类。
理由：仿真已有链接期替身（`sim/sdl/shim/sim_ledc.cpp` 等），多实现不需要运行期多态；虚函数会引入 vtable 与间接跳转，且在 60fps 路径上没有收益。
代价：无法在运行期切换实现（不需要）。

**ADR-02 BLE 用 PIMPL 而不是接口**
决策：`BleUartService` 公开头只留 class + `unique_ptr<Impl>`。
理由：泄漏的是**第三方类型**（`BLEDevice.h` 一族），不是行为；PIMPL 能一处隔离。
代价：一次堆分配（BLE 服务唯一一份），可接受。

**ADR-03 注册表用编译期数组 + `static_assert`，不用运行期注册**
决策：`kAppCatalog[]` + `AppId` 枚举 + 数量断言。
理由：嵌入式没有插件加载需求；编译期表让"漏注册"变成编译错误（现状是菜单少一格、运行期才看得出）。
代价：新增 App 要改枚举与表两处（但两处都在同一文件，且漏一处编译失败）。

**ADR-04 保留 LVGL 单屏模型**
决策：`push/pop` 继续 `lv_obj_clean(lv_scr_act())`。
理由：全部 App 的坐标按单屏 320×240 绝对定位写死；换多屏/转场要重排每一个 App 的布局，属于重做 UI 而非重构。
代价：无法做转场动画（列为 P2）。

**ADR-05 不引入 `onPause/onResume`**
决策：生命周期仍三方法。
理由：`push` 已销毁旧屏，暂停语义与退出等价；引入暂停态后"恢复时重建还是复用控件"没有唯一答案。
代价：将来要保留滚动位置需另做状态快照（P2）。

**ADR-06 服务 tick 带时间戳**
决策：`tick(uint32_t now_ms)`。
理由：节流逻辑从各服务搬到统一入参，`Every<>` 可复用于 App；`dt_ms` 让电荷积分有正确分母（修 `ina_service.cpp:84` 的隐式假设）。
代价：接口变更波及 2 个服务 + `AppManager`（一次改完）。

**ADR-07 串口单一 owner + 模式路由**
决策：`hal::serial` 唯一 owner，`SerialRouter` 决定当前消费者。
理由：UART 工具与 BLE 桥接抢同一 `Serial` 是现存缺陷，不修则 BLE 透传与工具回显互相吃数据。
代价：BLE 桥接与工具串口不能同时开启（物理上本来就只有一个 UART）。

---

## 20. 待确认

| 编号 | 事项 | 建议 |
|---|---|---|
| D1 | Voltmeter / DeviceInfo 复用同一 App 实例，还是参数化启动 | 复用（行为不变），参数化列 P2 |
| D2 | BLE PIMPL 用 `unique_ptr` 还是 `static Impl`（零堆） | 先 `unique_ptr`，上板看碎片 |
| D3 | 资源目录 `src/assets/` 还是 `src/ui/assets/` | `src/assets/` |
| D4 | host 单测是否并入 `pio test` | 独立 `tests/host/run.sh`，避免 PIO 拉嵌入式 target |
| D5 | B2 拆目录是否连带 `home_app` 移到 `apps/home/` | 是，一次到位 |
| D6 | 是否本轮就做 `SerialRouter`（涉及 BLE/工具串口互斥行为） | 是，B4c 内做；若想零行为变化可推迟到 B5 |
| D7 | `ui_common` 是否改名 `ui` | 改，纯机械替换 |
