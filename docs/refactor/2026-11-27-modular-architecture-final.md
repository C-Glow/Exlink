# Exlink 模块化架构重构方案（定稿 · 已施工）

> 状态：**B1–B6 已全部落地并验收**（2026-11-28）。本文档既是方案，也是这次重构的施工记录。
>
> 本文档取代此前两份过程稿：
> - `docs/refactor/2026-11-24-layered-modularization-plan.md`（问题清单 + 批次雏形）
> - `docs/refactor/2026-11-24-target-architecture-design.md`（分层契约详稿）
>
> 两份保留为历史记录，不再维护。本文档是唯一权威。
>
> 适用对象：ESP32-S3 / PlatformIO / Arduino 3.x / LVGL 8.2，板 `esp32-s3-devkitc-1`，
> 16 MB Flash，分区表 `my.csv`（factory 15 MB），`-DBOARD_HAS_PSRAM`。
>
> **验收实测（本机，全部退出码 0）**
>
> | 项 | 结果 |
> |---|---|
> | `bash sim/sdl/build.sh` | 通过，`sim/sdl/out/exlink_sim.exe` 8.1 MB |
> | `bash sim/sdl/verify.sh` | **通过 34 项，FAIL 0**（菜单流畅度加了 2 项，见 §12.2） |
> | `bash tests/host/run.sh` | **61 checks, 0 failures** |
> | `pio run -e esp32s3` | `SUCCESS`，RAM 18.6% (60,972 B)，Flash 8.4% (1,324,642 B)，`firmware.bin` **1,339,968 B**（基线 1,344,144，减 4,176 B） |
> | `python tools/check_layers.py` | 82 文件 / 198 处 include，**0 违规** |
>
> 上板冒烟 10 项（17.3）需真机，尚未执行 —— 这是唯一未完成的验收项。

---

## 1. 阅读指南

| 你的角色 | 该读 | 可以跳过 |
|---|---|---|
| 要动手改代码 | 2、4、5、6、7、15、16、附录 A、附录 B | 19、20 |
| 要评审方案 | 1–7、12、16、19、20 | 6 的函数签名细节 |
| 要上板验证 | 11、12、13、14、16 | 6、9、10 |
| 只想知道"为什么现在这样不行" | 2、20 | 其余 |

三条贯穿全文的判据，先记住：

1. **一个模块的边界，等于它公开头里出现的类型集合**。头文件泄漏第三方类型（`BLEDevice`、`lv_obj_t`、`TFT_eSPI`），边界就等于不存在。
2. **规则必须是可执行的 grep**。写在文档里但没人跑的规则，三个月后必然失效。
3. **每批都要能单独立回退**。一次把 30 个源文件搬进 9 个 App 目录 + 7 个新层目录的重构，出问题时无法定位是哪一步坏的。

---

## 2. 现状基线（本轮实测）

所有条目都用 `git`、`grep`、`wc`、`ls` 在本机核对过，不是推断。

### 2.1 仓库状态

| 事实 | 证据 |
|---|---|
| 分支 `main`，HEAD `bab41b4` | `git log --oneline -3` |
| 未提交 7 个文件，+226 / −54 | `git diff --stat` |
| 未提交清单 | `sim/sdl/shim/hal_display_sdl.cpp`、`sim/sdl/shim/sim_autopilot.cpp`、`sim/sdl/sim_main.cpp`、`sim/sdl/verify.sh`、`src/app/app_manager.cpp`、`src/app/app_manager.h`、`src/hal/display.cpp` |
| 固件产物 1,344,144 B | `.pio/build/esp32s3/firmware.bin` |
| 分区表 | `my.csv`：`factory, app, factory, 0x10000, 15M` |
| 工具链可用 | `pio` @ `~/.platformio/penv/Scripts/pio.exe`；clang 22.1.0；SDL3 @ `/d/PATH/SDL/SDL3-3.2.28` |

### 2.2 源码规模（合计 9,994 行）

| 文件 | 行数 | 备注 |
|---|---:|---|
| `src/main_png.c` | 7425 | 图片字节数组，占总量 74% |
| `src/app/apps/tool_apps.cpp` | 669 | **6 个 App 挤在一个文件** |
| `src/app/apps/home_app.cpp` | 215 | 菜单双真相源 |
| `src/hal/display.cpp` | 194 | 渲染 + 触摸 + 按键三件事 |
| `src/app/apps/power_app.cpp` | 185 | 直调 `Wire` + `digitalWrite` |
| `src/main.cpp` | 166 | `boot_then_home()` 占 `:24-104`（81 行，含动画三元素滑动） |
| `src/app/app_manager.cpp` | 116 | 含三条手势踩坑修复 |
| `src/hal/perf.cpp` | 107 | |
| `src/app/services/ina_service.cpp` | 86 | |
| `src/ui/ui_common.cpp` | 89 | |
| `src/hal/adc_stream.cpp` | 81 | |
| `src/app/services/ble_uart_service.cpp` | 70 | 含 `delay(100)` / `delay(500)` |
| `src/app/app_manager.h` | 64 | 含 `#define EXLINK_EVENT_BACK_LONGPRESS` |
| `src/ui/ui_common.h` | 63 | |
| `src/app/apps/pinmap_app.cpp` | 58 | |
| `src/hal/buzzer.cpp` | 34 | |
| 其余 14 个头文件 | 372 | `app.h`(28)、`ina_service.h`(51)、`adc_stream.h`(48)、`perf.h`(48)、`ble_uart_service.h`(47)、`pins.h`(43)、`display.h`(27)、`app_registry.h`(24)、`ui.h`(19)、`buzzer.h`(16)、`tool_apps.h`(9)、3 个 App 头 `home/pinmap/power_app.h`(各 4) |

### 2.3 结构问题清单（带行号）

| # | 问题 | 位置 | 后果 |
|---|---|---|---|
| P1 | 头文件里定义 `App* apps[]` | `src/app/app_registry.h:12-22` | 多处 include 即多重定义（ODR），靠"只被两个 TU 包含"侥幸不炸 |
| P2 | 菜单项与目标 App 两张表 | `src/app/apps/home_app.cpp:32-43`（`kMenu`）、`:45-49`（`kTargets`）、`:50`（`static_assert`） | `kMenu` 10 项、`kTargets` 10 项各自维护；`static_assert` 只比长度不比内容，错位编译期发现不了 |
| P3 | Home 反向 include 3 个 App 头（覆盖 8 个 App） | `src/app/apps/home_app.cpp:14-21`（`:18-20` 是 `pinmap_app.h`、`power_app.h`、`tool_apps.h`，`tool_apps.h` 一个头声明 6 个 App） | 新增 App 必须改 Home；Home 编译依赖所有 App |
| P4 | 6 个 App 挤在一个 669 行文件 | `src/app/apps/tool_apps.cpp` | 任一 App 改动全量重编；review 无法按 App 分配 |
| P5 | apps 层 16 处直调硬件 API（另有 2 处 `#include <Wire.h>`） | `ledc`：`tool_apps.cpp:71,78,87,88`；`pcnt`：`:542,547,553,576,577`（`:505` 是 `PCNT_UNIT_0` 常量）；`Serial`：`:232,233`；`Wire`：`power_app.cpp:152,153,154`；`digitalWrite`：`power_app.cpp:22,160` | 仿真靠替身头链接期拦截，真机上任何一处时序问题都要翻 App 源码 |
| P6 | BLE 服务头泄漏第三方类型 | `src/app/services/ble_uart_service.h:3-6`、`:32-39` | 任何 include 它的 TU 都拖进 BLE 栈头，编译期耦合 |
| P7 | 文本回调是裸函数指针 + 手动置空 | `tool_apps.cpp:637,641` | App 退出后若忘置空，下一帧写已销毁的 `lv_textarea` |
| P8 | 服务层做字符串格式化 | `src/app/services/ina_service.h:17-23` | 数据与展示耦合，无法单测数值逻辑，`snprintf` 在 tick 路径上 |
| P9 | `tick()` 无时间参数 | `src/app/app.h:25-27` | 每个服务各自 `millis()`；电荷积分没有 `dt`，`ina_service.cpp:84` 用"每次采样当单位"隐式假设 |
| P10 | App 直连导航单例 | `src/app/apps/home_app.cpp:196` | App 与调度器双向耦合，无法在 host 上单测导航 |
| P11 | 开机动画写在 main | `src/main.cpp:24-104`（81 行） | 外壳 166 行；`main.cpp:96-101` 直接引用 `home_app()` / `dso_app()` |
| P12 | 仿真器手工枚举源文件 | `sim/sdl/build.sh:121-135`（13 个：12 工程 + 1 第三方）、`:142-153`（10 个 shim） | 拆目录必炸；新人加文件漏登记 → 链接错误 |
| P13 | `app_registry::apps` 越界读 | `sim/sdl/sim_main.cpp:275` 取 `apps[i+1]`，i=0..8，而 `apps[]` 只有 9 项 | 数字键 9 读到 `apps[9]`（越界）；且注释说"顺序同 app_registry"，实际与菜单顺序不一致 |
| P14 | 历史遗留旧固件 | `test/IIC扫描.cpp`、`test/main.cpp`、`test/README` | 不参与构建，但会误导"这是测试目录" |

---

## 3. 设计目标与非目标

### 3.1 目标（每条都可判定）

| 编号 | 目标 | 判定方式 |
|---|---|---|
| G1 | **单 App 改动只重编该 App** | B2 后改 `apps/pwm/pwm_app.cpp`，`build.sh` 输出中只有该 `.o` 与最终链接重新执行 |
| G2 | **业务层不认识硬件寄存器** | `src/apps/` 与 `src/shell/` 下这两条 grep 均为空：`grep -rn -e ledc -e pcnt_ -e digitalWrite -e 'Wire\.'`（寄存器与 GPIO API）、`grep -rn -e '<Wire.h>' -e '<TFT_eSPI.h>' -e '<driver/'`（直接 include 平台头）。注释里提到 `analogRead` 不算违规，故不列该关键词 |
| G3 | **新增 App 只动两处且漏改即编译失败** | 加 `AppId` 枚举项 + 加 `kAppCatalog[]` 一行；漏加表项触发 `static_assert` |
| G4 | **数值逻辑可在 PC 上单测** | `bash tests/host/run.sh` 不链接 Arduino/LVGL，U01–U10 共 61 条断言全绿 |
| G5 | **分层规则自动拦截** | `python tools/check_layers.py` 返回 0；故意插一条违规 include 返回 1 |
| G6 | **行为零变化** | 每个批次后 `bash sim/sdl/verify.sh` 的 **32 项运行时断言**数量不减、全绿；上板冒烟清单全过（基线实测见 16.1） |

### 3.2 非目标（明确不做，避免范围蔓延）

| 不做 | 原因 |
|---|---|
| RTOS 化（App 独立任务 / 队列） | 全部 UI 在 loopTask 单线程，引入任务就要引入锁；当前帧预算够用（见 13.3），收益为负 |
| 升级 LVGL 9 | API 大改（`lv_disp_drv_t` → `lv_display_t`、事件码重命名），与"行为零变化"冲突 |
| 双缓冲 / DMA 刷屏 | TFT_eSPI 在 S3 官方不支持 DMA（`display.cpp:24-26` 已记录）；双缓冲要 150 KB PSRAM 且收益在 SPI 带宽外 |
| 全 App 强制 view/ctrl 二分 | 只有 >250 行的 App 才拆（见 8.2），否则是给 58 行的 App 硬造两个文件 |
| 转场动画、多屏栈 | LVGL 单屏模型 + 全 App 绝对坐标写死（`ADR-04`），属重做 UI |
| `onPause` / `onResume` | `push` 已销毁旧屏，暂停语义与退出等价（`ADR-05`） |
| 引入新的第三方库 | 现有 4 个（lvgl / TFT_eSPI / INA / CST816T）已覆盖全部需求 |

### 3.3 硬约束

| 约束 | 来源 |
|---|---|
| C++17（`-std=c++17`） | `sim/sdl/build.sh:70`；固件侧 PIO 默认 gnu++11 起步，17 特性可用 |
| 保留 `name()` 返回字符串逐字节不变 | `verify.sh:79,196` 按字符串遍历；`sim_main.cpp:144` 用 `strcasecmp` 匹配。改一个字母 → 断言静默少跑而非报错 |
| 保留三条手势修复 | `app_manager.cpp:44-111` 的 `swipeBound_` / `bubble_events` / `lv_indev_wait_release`，`verify.sh` 有 4 项守着 |
| Flash 增量 ≤ +2 KB，RAM 增量 ≤ +0.6 KB | 见 13 节预算表 |
| `platformio.ini` 只加一行 `extra_scripts` | PIO 递归发现 `src/`，无需其他配置 |
| 不改 `lib/` 下第三方库 | 4 个库均有本地修改风险，本轮不碰 |

---

## 4. 执行上下文与并发模型

### 4.1 三个上下文

| 编号 | 上下文 | 入口 | 干什么 |
|---|---|---|---|
| C1 | `loopTask`（Arduino `loop()`，优先级 1） | `src/main.cpp:132` `loop()` | LVGL 定时器、App `onLoop`、服务 `tick`、按键扫描、蜂鸣器 |
| C2 | 硬件定时器 ISR（1 ms） | `src/hal/display.cpp` `init()` 注册 | 只做 `lv_tick_inc(1)` |
| C3 | BLE 协议栈任务（BTU/BTC） | `ble_uart_service.cpp:14-27` 的三个回调 | `onConnect` / `onDisconnect` / `onWrite` |

### 4.2 跨上下文共享数据（完整清单）

| 变量 | 写者 | 读者 | 类型 | 是否需同步 |
|---|---|---|---|---|
| `deviceConnected_` (`ble_uart_service.h:41`) | C3 | C1 | `bool` | 单字节写，读可能读到旧值 → **行为可接受**（下一秒就一致），但需 `volatile` 或原子，见下 |
| `oldDeviceConnected_` (`:42`) | C1 | C1 | `bool` | 否 |
| `InaData data_` (`ina_service.h:38`) | C1 | C1 | 结构体 | 否 |
| `lv_tick` 计数 | C2 | C1 | `uint32_t` | LVGL 内部处理，勿动 |
| `Serial` 缓冲 | C3（`onWrite` 里 `Serial.write`）+ C1 | C1 | 库内部 | **当前无保护**，见 7.3 |

### 4.3 无锁规则

1. **`volatile` 不是同步**。它只阻止编译器优化掉读写，不保证原子性与顺序。当前 `deviceConnected_` 是普通 `bool`，靠"1 字节写不会撕裂"侥幸工作；改成 `std::atomic<bool>` 是零成本的正确做法（`atomic<bool>` 在 ARM 上是 `ldrb`/`strb` + 屏障）。
2. **跨上下文只允许传 32 位对齐的标量**。结构体一律走"写者整体生成 → 读者整体拷贝"的双缓冲，或干脆只在本上下文读写。
3. **C3 不得调用任何会分配内存或阻塞的 API**。`ble_uart_service.cpp:25` 在 C3 里 `Serial.write`、`:55-56` 在 C1 里 `txChar_->setValue` + `notify` —— 后者是对的（C1 调用），前者要改成"写入环形缓冲，C1 取走"。
4. **ISR（C2）只允许 `lv_tick_inc`**。任何其他逻辑进 ISR 都要先证明 <10 µs。

### 4.4 启动时序（目标态）

```
setup()
  ├─ Serial.begin(115200)                     // 调试口
  ├─ hal::buzzer::init()
  ├─ hal::display::init()                     // TFT + indev + 1ms tick 定时器
  ├─ shell::boot::run()                       // 开机动画，结束时 nav.start(AppId::Home)
  │    └─ (2s 闸门) → Navigator::start(Home)
  ├─ shell::wiring::init_services()           // 注册 + begin（全部非阻塞）
  │    ├─ services::ina().begin()
  │    └─ services::ble_uart().begin()
  └─ 打印 "[BOOT] setup done"

loop()
  ├─ hal::perf::frame_begin()
  ├─ uint32_t now = millis()
  ├─ lv_timer_handler()                       // 返回下次到期毫秒
  ├─ AppManager::loop(now)                    // 栈顶 onLoop(now) + 各 service tick(now)
  ├─ hal::buzzer::tick()
  ├─ delay(clamp(next_ms, 1, 5))
  └─ hal::perf::frame_end()
```

关键点：`boot::run()` 里的动画结束回调不再直接 `AppManager::instance().start(home_app())`，而是 `nav.start(AppId::Home)` —— 外壳只认 `AppId`，不认具体 App 类。

---

## 5. 模块划分总表

**目录即分层**。`src/` 下的一级目录就是层，层内再分模块。跨层只能向下，同层只能通过公开头。

| 层 | 目录 | 模块（每个模块 = 一个目录或一组同名文件） | 公开头 | 允许依赖 | 禁止依赖 | owner |
|---|---|---|---|---|---|---|
| **L4 外壳** | `src/main.cpp`、`src/shell/`、`src/app/app_manager.*`、`src/app/catalog.*`、`src/app/nav.h` | `shell/boot`、`shell/wiring`、`app_manager`、`catalog`、`nav` | `nav.h`、`app_manager.h`（仅 shell 用） | 全部 | — | 组合根 |
| **L3 应用** | `src/app/app.h`、`src/app/app_context.h`、`src/apps/<name>/` | `app.h`（App 基类）、`app_context.h`（注入契约）、9 个 App 目录 | `app.h`、`app_context.h`、各 `xxx_app.h` | L2、L1、L0、`ui/`、`assets/` | **其它 App**、`app_manager.h` | 按 App 分 |
| **L2 领域** | `src/domain/` | `units`、`ina_sample`、`ina_convert`、`freq_measure`、`fmt`、`menu_model`、`spsc_ring`、`every` | 各自同名头 | 仅 C++ 标准库 | Arduino、Wire、LVGL、任何 driver、任何 hal | 算法 |
| **L2 服务** | `src/services/` | `ina`、`ble_uart`、`serial_router` | 同名头 | L2 domain、L1、L0 | LVGL、`app_manager.h` | 服务 |
| **L1 驱动** | `src/drivers/` | `pwm_out`、`pulse_counter`、`digipot`、`gpio_out`、`ble_link`、`panel_st7789`、`touch_cst816t`、`keys`、`i2c_scanner` | 同名头 | L0、L2 domain | **LVGL**（`panel`/`touch` 自身实现除外）、L2 服务、L3 | 硬件 |
| **L0 抽象** | `src/hal/` | `i2c_bus`、`serial`、`adc_stream`、`display`、`buzzer`、`perf`、`pins`、`input_events` | 同名头 | 仅 ESP-IDF / Arduino core | LVGL（`display` 除外）、任何 L1+ | 硬件 |
| **UI 支撑** | `src/ui/` | `ui`（原 `ui_common`） | `ui/ui.h` | `assets/` | L1 driver、L2 服务、L3 App | UI |
| **资源** | `src/assets/` | `images.c`（原 `main_png.c`）、`icons.h`（原 `ui.h`） | `assets/icons.h` | 无 | 无 | 资源 |

### 5.1 为什么这样切

- **`domain` 与 `services` 都叫 L2 但目录分开**：`domain` 是纯函数（可 host 单测、零依赖），`services` 有状态且碰硬件。混在一起会让"能不能单测"变成看具体文件。
- **`drivers` 与 `hal` 都碰硬件但分开**：`hal` 是"这块板子上有什么总线/外设"（`i2c_bus`、`serial`、`adc_stream`），`drivers` 是"接在这条总线上的某个器件"（`digipot` 在 `i2c_bus` 上、`pulse_counter` 用 PCNT 单元）。器件可换，总线不换。
- **`ui` 独立成层而不是放进 `apps`**：`ui_common.h` 63 行被 3 个 App 共用，`pinBadge` 共 19 个调用点（`power_app.cpp:45-46` 2 处、`tool_apps.cpp:34-35/182-184/279-281/409-410/516-517/606-608` 15 处、`pinmap_app.cpp:48,50` 两处循环内调用）。放进 `apps` 就得让 App 互相 include，与 R1 冲突。
- **`assets` 独立**：`main_png.c` 7425 行 / 2.8 MB，改动频率与代码完全不同；PIO 递归编译，目录位置不影响构建。

### 5.2 命名空间规范

| 层 | namespace | 示例 |
|---|---|---|
| L0 | `hal::<module>` | `hal::i2c_bus::write()`、`hal::serial::read_line()` |
| L1 | `drivers::<module>` | `drivers::pwm_out::set_freq()`、`drivers::digipot::write()` |
| L2 domain | `domain`（扁平） | `domain::format_volts()`、`domain::InaSample` |
| L2 services | `services` | `services::ina()`、`services::ble_uart()` |
| UI | `ui` | `ui::build_top_bar()`、`ui::pin_badge()` |
| L3 | 无 namespace（`App` 子类在匿名 namespace 内） | `class PwmApp : public App` |
| L4 | `shell` | `shell::boot::run()`、`shell::wiring::init()` |

`App`、`BackgroundService`、`Navigator`、`AppContext` 在全局命名空间（框架类型，数量少，加 namespace 只是噪音）。

---

## 6. 模块契约明细

以下每个头都是**完整签名**，照抄即可编译。实现细节留给施工批次。

### 6.1 L3 框架：`src/app/app.h`

```cpp
#pragma once
#include <cstdint>

// App 生命周期三段。框架在 onEnter 前已 lv_obj_clean(lv_scr_act())。
class App {
public:
    virtual const char* name() const = 0;
    virtual void onEnter() = 0;
    virtual void onExit() {}
    // now_ms 由 AppManager 统一传入（同一次 loop 内所有 App/服务看到同一个时间）
    virtual void onLoop(uint32_t now_ms) { (void)now_ms; }
    virtual ~App() = default;
};

// 后台常驻服务：无 UI，setup 时 begin()，每帧 tick()。
class BackgroundService {
public:
    virtual void begin() = 0;
    virtual void tick(uint32_t now_ms) = 0;
    virtual ~BackgroundService() = default;
};
```

**变更点**：`onLoop()` → `onLoop(uint32_t now_ms)`；`tick()` → `tick(uint32_t now_ms)`。理由见 `ADR-06`。

**兼容影响**：9 个 App 全部要改签名（机械替换），2 个服务要改（`ina` 用真实 `dt`，`ble_uart` 用绝对时间做重广播节流）。

### 6.2 L3 框架：`src/app/app_context.h`

```cpp
#pragma once
#include <cstdint>

// App 需要的一切外部能力，通过 AppContext 注入，不直接摸单例。
// 由 shell 在启动时构造一份，AppManager 传给 onEnter。
struct AppContext {
    // 导航：App 不 include app_manager.h
    struct Nav {
        void (*push)(uint8_t app_id, void* self);
        void (*pop)(void* self);
        bool (*at_home)(void* self);
    } nav;
    void* self = nullptr;   // 传给上面三个函数指针，通常是 AppManager 单例地址

    // 服务访问器（避免 App 直接 include services/xxx.h 拿单例）
    struct Services {
        void* (*ina)(void);
        void* (*ble_uart)(void);
    } services;
};
```

**为什么用函数指针而不是虚接口**：与 `ADR-01` 一致 —— 只有一份实现，虚函数带来 vtable 与间接跳转，在 60 fps 路径上没有收益。`void*` 是刻意的：`app_context.h` 不 include 任何 service 头，避免 L3 → L2 的头依赖。

**为什么不用 `AppManager&` 直接传**：那会让 `app_context.h` include `app_manager.h`，等于把导航单例重新泄漏给每个 App。

### 6.3 L3 框架：`src/app/nav.h`（导航接口，取代 `AppManager::instance().push`）

```cpp
#pragma once
#include <cstdint>
#include "catalog.h"

// 外壳与 App 之间唯一的导航通道。App 通过 AppContext::nav 拿到它的函数指针对，
// 外壳（shell / boot / main）直接调用全局实例。
class Navigator {
public:
    virtual ~Navigator() = default;
    virtual void start(AppId home) = 0;
    virtual void push(AppId id) = 0;
    virtual void pop() = 0;
    virtual bool at_home() const = 0;
    virtual int  depth() const = 0;
    virtual const char* current_name() const = 0;   // 给 sim 的 dump 用
};

Navigator& navigator();
```

`app_manager.h` 里的 `class AppManager` 改为 `class AppManager : public Navigator`，其余保持不变（含三条手势修复）。**`navigator()` 只允许在 `shell/`、`main.cpp`、`app_manager.cpp`、`sim/` 里出现**。

### 6.4 L4 注册表：`src/app/catalog.h` / `src/app/catalog.cpp`

```cpp
#pragma once
#include <cstdint>
#include "app/app.h"

// 新增 App = 加一个枚举项 + 在 catalog.cpp 的 kAppCatalog 加一行。
// 漏加表项 → kAppCatalog 长度与 AppId::COUNT 不等 → static_assert 编译失败。
enum class AppId : uint8_t {
    Home = 0,
    PinMap,
    Power,
    Pwm,
    Uart,
    I2c,
    Dso,
    Freq,
    Wireless,
    COUNT
};

struct AppEntry {
    AppId         id;
    App*        (*factory)();      // 返回单例引用
    const char*   name;            // 必须与 App::name() 逐字节一致（verify.sh 依赖）
    const char*   menu_label;      // 主菜单格子上的文字（可为 nullptr = 不进菜单）
    const void*   icon;            // const lv_img_dsc_t*，为 nullptr 时不画图标
    const char*   route;           // 纯字符串 id，给 sim 的 --app 参数兼容用
};

// 长度契约：kAppCatalogCount 必须等于 (int)AppId::COUNT
extern const AppEntry kAppCatalog[];
extern const int kAppCatalogCount;

// 按 id / 按名字 / 按 route 查；找不到返回 nullptr。
const AppEntry* catalog_find(AppId id);
const AppEntry* catalog_find_by_name(const char* name);   // strcasecmp
const AppEntry* catalog_find_by_route(const char* route);

// 主菜单项（只含 menu_label != nullptr 的条目），顺序 = kAppCatalog 顺序
const AppEntry* catalog_menu_items(int* count_out);
```

实现要点（`catalog.cpp`）：

```cpp
#include "catalog.h"
#include "devices_headers..."  // 只在 .cpp 里 include 各 App 头

const AppEntry kAppCatalog[] = {
    {AppId::Home,     &home_app,     "HOME",       nullptr,      nullptr, "HOME"},
    {AppId::PinMap,   &pinmap_app,   "Pin Map",    "Pin Map",    &pinmap_png,  "PIN MAP"},
    {AppId::Power,    &power_app,    "DC POWER",   "DC POWER",   &power_png,   "DC POWER"},
    {AppId::Pwm,      &pwm_app,      "PWM OUT",    "PWM OUT",    &pwm_png,     "PWM OUT"},
    {AppId::Uart,     &uart_app,     "UART",       "UART",       &usarthelper_png, "UART"},
    {AppId::I2c,      &i2c_app,      "I2C SCAN",   "I2C SCAN",   &i2c_png,     "I2C SCAN"},
    {AppId::Dso,      &dso_app,      "Simple DSO", "Simple DSO", &DSO_png,     "Simple DSO"},
    {AppId::Freq,     &freq_app,     "FRE Count",  "FRE Count",  &FREcounter_png, "FRE Count"},
    {AppId::Wireless, &wireless_app, "BLE UART",   "BLE UART",   &wireless_png, "BLE UART"},
};
const int kAppCatalogCount = (int)(sizeof(kAppCatalog) / sizeof(kAppCatalog[0]));
static_assert(sizeof(kAppCatalog) / sizeof(kAppCatalog[0]) == (size_t)AppId::COUNT,
              "kAppCatalog 长度必须等于 AppId::COUNT（每加一个 AppId 必须加一条表项）");
```

**主菜单 10 项 vs 9 个 AppId 的处理**：`home_app.cpp:32-43` 的 `kMenu` 10 个菜单项里，`Voltmeter` 复用 `Power`、`Device` 复用 `PinMap`（`:45-49` 的 `kTargets`）。catalog 里把这两条做成**别名菜单项**，指向同一 `AppId`：

```cpp
// 菜单别名：同一 AppId 两个入口（现状行为，不改）
struct MenuAlias { const char* label; const void* icon; AppId target; };
extern const MenuAlias kMenuAliases[];
extern const int kMenuAliasCount;
```


`catalog_menu_items()` 返回"主表项 + 别名"合并后的视图，顺序与现有 `kMenu` 逐项一致：Pin Map、DC POWER、PWM OUT、UART、I2C SCAN、Voltmeter(→Power)、Simple DSO、BLE UART、FRE Count、Device(→PinMap)。

> **顺序陷阱**：现有 `kMenu`（`home_app.cpp:32-43`）顺序是 Pin Map / DC POWER / PWM OUT / UART / I2C SCAN / Voltmeter / Simple DSO / BLE UART / FRE Count / Device，而 `app_registry::apps[]`（`app_registry.h:12-22`）顺序是 home / pinmap / power / pwm / i2c / uart / dso / freq / wireless —— 第 4、5、6 项不一样（uart 与 i2c 互换）。`sim_main.cpp:275` 的数字键注释"顺序同 app_registry"说的是注册表顺序，与菜单顺序无关。迁移时两套顺序各自原样保留：catalog 主表顺序 = `apps[]` 顺序，菜单顺序 = 别名表叠出的 `kMenu` 顺序。

### 6.5 L0：`src/hal/i2c_bus.h`（新增，修总线双 owner）

```cpp
#pragma once
#include <cstdint>

namespace hal {
namespace i2c_bus {

// 唯一 owner：第一个调 ensure() 的人完成初始化，之后所有人共用同一条总线。
// 返回 false 表示总线起不来（引脚占用 / 时钟失败），调用方按降级矩阵处理。
bool ensure();

// 单次写：addr 为 7 位地址；data/len 可为 nullptr/0，等价于探测。
bool write(uint8_t addr, const uint8_t* data, uint8_t len);

// 单次读：先写 reg（reg_len 可为 0 表示直接读），再读 len 字节。
bool read_reg(uint8_t addr, const uint8_t* reg, uint8_t reg_len,
              uint8_t* out, uint8_t len);

// 探测：返回 ACK 的设备地址（0 = 无应答）。
uint8_t probe(uint8_t addr);

} // namespace i2c_bus
} // namespace hal
```

**解决的问题**：`src/app/services/ina_service.cpp:17` 调 `Wire.begin(18,21)`；`src/hal/display.cpp:14` 构造 `CST816T touch(18,21,16,-1)`，该库内部同样初始化 Wire。两个 owner 抢同一条总线，谁后 init 谁生效，且失败无人知晓。

**迁移后**：`hal::i2c_bus::ensure()` 是唯一初始化点（`shell::wiring` 在 `hal::display::init()` 之前调一次）；`drivers::touch_cst816t` 与 `services::ina` 都走 `hal::i2c_bus`，不再各自 `Wire.begin`。

### 6.6 L0：`src/hal/serial.h`（新增，UART 唯一 owner）

```cpp
#pragma once
#include <cstdint>
#include <cstddef>

namespace hal {
namespace serial {

void begin(uint32_t baud);
void end();

// 非阻塞读一行（到 '\n' 或缓冲满）。返回实际字节数；0 = 暂无完整行。
// 内部维护行缓冲，跨帧的半行不会丢。
size_t read_line(char* out, size_t cap);

// 非阻塞写：返回实际写入字节数（可能小于 len）。
size_t write(const uint8_t* data, size_t len);

int available();

} // namespace serial
} // namespace hal
```

`hal::serial` 是全局唯一碰 `Serial` 对象的模块。`services::serial_router` 决定当前谁消费输入（UART 工具 / BLE 桥接），互斥语义见 7.3。

### 6.7 L0：`src/hal/input_events.h`（新增，事件码搬家）

```cpp
#pragma once
#include <lvgl.h>

// 长按 PUSH 键返回的自定义事件码。
// 为什么不用 LV_EVENT_LONG_PRESSED：该事件码对触摸屏同样会触发（按住约 400ms 就发），
// 于是用户在子页面长按屏幕会被当成返回，pop 回主菜单时手指还没松开，
// 松手那次点击又落在主菜单格子上 → 立刻又进入子页面，表现为「退出一下又自己进来」。
// 用自定义码后语义明确：只有按键扫描代码会发送它，触摸长按永远进不到返回逻辑。
//
// LVGL 8 约定：用户自定义事件码取 _LV_EVENT_LAST 之后的值（v9 才改名 LV_EVENT_CUSTOM_FIRST）。
#define EXLINK_EVENT_BACK_LONGPRESS ((lv_event_code_t)(_LV_EVENT_LAST + 1))
```

从 `app_manager.h:18` 原样搬出。理由：`hal/display.cpp:7` 反向 include `../app/app_manager.h` 只是为了拿这一个宏 —— 一个事件码不该让 HAL 依赖外壳。

### 6.8 L1：`src/drivers/pwm_out.h`

```cpp
#pragma once
#include <cstdint>

namespace drivers {
namespace pwm_out {

// 配置并启动输出。freq_hz=0 或 duty_pct=0 等价于 stop()。
// 内部只在参数变化时重配 LEDC（对应现状 tool_apps.cpp:86 的变更检测）。
bool start(uint32_t freq_hz, uint8_t duty_pct);

// 只改占空比（频点不变时走这条，省一次 timer 重配）
bool set_duty(uint8_t duty_pct);

// 停止输出并归零（对应现状 tool_apps.cpp:71,78 的"离开界面立即停输出"）
void stop();

uint32_t freq_hz();
uint8_t  duty_pct();

} // namespace pwm_out
} // namespace drivers
```

### 6.9 L1：`src/drivers/pulse_counter.h`

```cpp
#pragma once
#include <cstdint>

namespace drivers {
namespace pulse_counter {

// PCNT_UNIT_0 + PCNT_CHANNEL_0，输入脚固定 hal::pins::PWM_PIN（现状 5 脚）
bool start();

// 读并清零（对应现状 tool_apps.cpp:547,553 的 read+clear 组合）
uint16_t read_and_reset();

void stop();     // 对应现状 :542 pcnt_counter_pause

} // namespace pulse_counter
} // namespace drivers
```

**语义保持**：现状 `freq_app` 每 125ms 读一次、乘 8（`tool_apps.cpp:551`）。`×8` 属频点换算，留在 `domain::freq_measure`；driver 只回原始计数。

### 6.10 L1：`src/drivers/digipot.h`

```cpp
#pragma once
#include <cstdint>

namespace drivers {
namespace digipot {

// MCP4017 @ 0x2F，单字节写即设定抽头（对应现状 power_app.cpp:152-154）
bool write(uint8_t value);

// 读回软件侧记录值（器件不可读，只能记）
uint8_t value();
void set_value(uint8_t value);   // 只更新记录，不写器件

} // namespace digipot
} // namespace drivers
```

**顺带修一个现存缺陷**：`power_app.cpp:180` 的 `potValue_` 只在 `digipotInc/Dec` 里更新；三个预设按钮（`:164-166`）直接写器件 `0x10/0x2C/0x56`、不更新记录。于是用户点过 5V 预设后再按 `+`，写出的是 `0x11` 而非 `0x2D` —— 电位器实际输出与软件认知错位。迁移后 `digipot::write()` 内部同步 `value_`，预设与加减共用同一条路径。

### 6.11 L1：`src/drivers/gpio_out.h`

```cpp
#pragma once

namespace drivers {
namespace gpio_out {

// 电源输出开关（现状 power_app.cpp:22,160 的 digitalWrite(LED_PIN, ...)）
void power_set(bool on);
bool power_get();

} // namespace gpio_out
} // namespace drivers
```

### 6.12 L1：`src/drivers/ble_link.h`（PIMPL 隔离 BLE 第三方类型）

```cpp
#pragma once
#include <cstdint>
#include <cstddef>

namespace drivers {
namespace ble_link {

// 收到一帧数据时的回调。**在 BLE 协议栈任务上下文里调用**，实现只允许做入队。
using RxSink = void (*)(const uint8_t* data, size_t len);

bool init(const char* device_name);     // 对应现状 BLEDevice::init("Exlink")
void set_rx_sink(RxSink sink);

bool connected();
void start_advertising();

// 发送（C1 调用；内部处理 notify）
bool send(const uint8_t* data, size_t len);

// 轮询"连接状态是否变化"：有变化则写入 *now_connected 并返回 true
bool take_connection_event(bool* now_connected);

} // namespace ble_link
} // namespace drivers
```

**`ble_link.cpp` 是全局唯一 include `BLEDevice.h` 一族的地方**。内部 `struct Impl { BLEServer* server; BLECharacteristic* tx; BLECharacteristic* rx; ... };` 用函数内静态对象（零堆，见 `D2`）。

### 6.13 L1：`src/drivers/panel_st7789.h` / `touch_cst816t.h`

```cpp
// panel_st7789.h
#pragma once
namespace drivers { namespace panel_st7789 {
void init();
void push_area(int x, int y, int w, int h, const void* pixels, bool swap_bytes);
} } // namespace

// touch_cst816t.h
#pragma once
namespace drivers { namespace touch_cst816t {
bool init();
struct Point { int x, y; bool pressed; };
Point read();     // 已做坐标变换（现状 display.cpp:62-63 的 tp.y / SCREEN_H - tp.x）
} } // namespace
```

`hal/display.cpp` 的 `disp_flush_cb`（`:35-49`）与 `touchpad_read_cb`（`:51-65`）改为调这两个 driver。**坐标变换的注释必须连注释一起搬**：`display.cpp:57-61` 的四角实测数据（左上 226,23 / 右上 224,275 / 左下 4,40 / 右下 18,278 / 中心 117,129）是校准依据，丢了以后没人知道为什么是 `SCREEN_H - tp.x`。

### 6.14 L1：`src/drivers/keys.h`

```cpp
#pragma once
#include <cstdint>

namespace drivers {
namespace keys {

enum class Key : uint8_t { NONE, RIGHT, LEFT, PUSH };

void init();

// 非阻塞扫描，带长按判定（现状 display.cpp:67-130 的 keypad_read_cb 逻辑）。
// 长按触发时返回一次 PUSH，内部用 long_sent 防重复。
Key scan(uint32_t now_ms);

bool long_pressed();

} // namespace keys
} // namespace drivers
```

### 6.15 L2 domain（纯计算，可用 host clang 直接单测）

```cpp
// domain/units.h
namespace domain {
float milli_volts_to_volts(uint32_t mv);
float micro_amps_to_amps(int64_t ua);
float watts(float v, float a);
} // namespace domain

// domain/ina_sample.h —— 数值样本（取代 ina_service.h:17-23 的 InaData 字符串结构）
namespace domain {
struct InaSample {
    float    volts;
    float    amps;
    float    watts;
    float    charge_mah;
    bool     valid;
    uint32_t stamp_ms;    // 采样时刻，供算真实 dt
};
} // namespace domain

// domain/ina_convert.h —— 原始寄存器值 → InaSample（可单测）
namespace domain {
struct InaRaw { uint32_t bus_mv; int64_t shunt_ua; };
InaSample convert(const InaRaw& raw, uint32_t now_ms, uint32_t prev_ms,
                  float prev_charge_mah);
} // namespace domain

// domain/freq_measure.h
namespace domain {
constexpr uint32_t kSampleWindowMs = 125;   // 现状 tool_apps.cpp:506
uint32_t pulses_to_hz(uint16_t count, uint32_t window_ms = kSampleWindowMs);
} // namespace domain

// domain/fmt.h —— 数值 → 展示字符串（UI 用；现状在 ina_service.cpp:80-85 做）
namespace domain {
void format_volts(char* out, int cap, float v);   // >10 用 2 位小数，否则 3 位
void format_amps(char* out, int cap, float a);
void format_watts(char* out, int cap, float w);
void format_mah(char* out, int cap, float mah);
} // namespace domain

// domain/spsc_ring.h —— 单生产者单消费者环形缓冲（BLE 接收用，免锁）
namespace domain {
class SpscRing {
public:
    SpscRing(uint8_t* storage, uint32_t cap);
    bool     push(const uint8_t* data, uint32_t len);   // C3 调，满则丢并返回 false
    uint32_t pop(uint8_t* out, uint32_t cap);           // C1 调
    uint32_t size() const;
private:
    uint8_t* buf_; uint32_t cap_;
    volatile uint32_t head_ = 0, tail_ = 0;   // 32 位对齐、单写单读，免锁
};
} // namespace domain

// domain/every.h —— 节流闸（服务与 App 共用）
namespace domain {
class Every {
public:
    explicit Every(uint32_t interval_ms) : interval_(interval_ms) {}
    bool due(uint32_t now_ms) {
        if (now_ms - last_ < interval_) return false;
        last_ = now_ms;
        return true;
    }
    void reset(uint32_t now_ms) { last_ = now_ms; }
private:
    uint32_t interval_;
    uint32_t last_ = 0;
};
} // namespace domain

// domain/menu_model.h —— 主菜单布局（设计稿快照：当时是 3 列，
// 2026-11-28 改成 4 列 66x76，理由见 §12.2）
namespace domain {
constexpr int kMenuCols = 3, kMenuCellW = 88, kMenuCellH = 76;
constexpr int kMenuColStep = 92, kMenuRowStep = 78;
constexpr int kMenuPanelX = 20, kMenuPanelY = 4;
constexpr int kMenuPanelW = 280, kMenuPanelH = 236;
struct CellRect { int x, y, w, h; };
CellRect menu_cell_rect(int index);
int menu_row_count(int item_count);
} // namespace domain
```

### 6.16 L2 services

```cpp
// services/ina.h
#pragma once
#include "app/app.h"
#include "domain/ina_sample.h"
#include "domain/every.h"

namespace services {

class Ina : public BackgroundService {
public:
    void begin() override;
    void tick(uint32_t now_ms) override;

    const domain::InaSample& sample() const { return sample_; }
    void set_sampling(bool on) { sampling_ = on; }
    bool ready() const { return sample_.valid; }

private:
    bool probe();
    void configure(uint8_t dev);
    void read_once(uint32_t now_ms);

    domain::InaSample sample_{};
    bool sampling_ = true;
    bool bus_ok_ = false;
    uint8_t dev_ = 0;
    domain::Every probe_gate_{3000};    // 现状 ina_service.cpp:52 的 3s 重试
    domain::Every sample_gate_{100};    // 现状 ina_service.h:48 的 100ms 采样
    uint32_t last_sample_ms_ = 0;
};

Ina& ina();
} // namespace services
```

```cpp
// services/ble_uart.h —— 头文件里不再出现任何 BLE 类型
#pragma once
#include "app/app.h"
#include <cstddef>

namespace services {

class BleUart : public BackgroundService {
public:
    void begin() override;
    void tick(uint32_t now_ms) override;

    void set_baud(uint32_t baud);
    uint32_t baud() const { return baud_; }

    using TextSink = void (*)(const char* text);
    void set_text_sink(TextSink sink) { sink_ = sink; }

    bool connected() const { return connected_; }

private:
    static void on_rx(const uint8_t* data, size_t len);   // 由 ble_link 在 C3 调用
    bool connected_ = false;
    bool was_connected_ = false;
    uint32_t baud_ = 115200;
    TextSink sink_ = nullptr;
    uint32_t reconnect_at_ms_ = 0;   // 取代现状 ble_uart_service.cpp:62 的 delay(500)
};

BleUart& ble_uart();
} // namespace services
```

```cpp
// services/serial_router.h —— 单一 UART 的消费权仲裁
#pragma once
namespace services {
enum class SerialConsumer { None, UartTool, BleBridge };
void serial_router_set(SerialConsumer who);
SerialConsumer serial_router_get();
bool serial_router_claim(SerialConsumer who);     // 后来者抢占，返回是否拿到
void serial_router_release(SerialConsumer who);
} // namespace services
```

### 6.17 `ble_uart.cpp` 重写要点

| 现状 | 目标 | 理由 |
|---|---|---|
| `onWrite` 里 `Serial.write`（`ble_uart_service.cpp:25`，C3 上下文） | 写入 `domain::SpscRing`，C1 的 `tick` 取走再 `hal::serial::write` | C3 不得阻塞、不得碰 `Serial` |
| `tick` 里 `delay(100)`（`:58`） | 删掉；每帧最多转发 `hal::serial::available()` 个字节 | 100ms 阻塞让整机停 6 帧 |
| `tick` 里 `delay(500)`（`:62`） | `reconnect_at_ms_ = now_ms + 500`，下一帧比较 | 同上 |
| `setBaud` 里 `Serial.end(); Serial.begin()`（`:47-48`） | 转发给 `hal::serial::begin(baud)` | 唯一 owner |
| `Serial.readStringUntil`（`:54`） | `hal::serial::read_line(buf, cap)` | 避开 `String` 堆分配 |

### 6.18 UI 支撑

```cpp
// ui/ui.h（原 ui_common.h；namespace ui_common → ui）
#pragma once
#include <lvgl.h>

namespace ui {

struct PinBadge { const char* top; const char* bottom; uint32_t color; };
struct BadgeSize { int w, h, top_font, bottom_font, top_pad, bottom_pad; };
constexpr BadgeSize kBadgeTall{21, 65, 12, 16, 0, 0};
constexpr BadgeSize kBadgeFlat{50, 35, 12, 16, 2, 0};

lv_obj_t* build_top_bar(lv_obj_t* parent, const char* title, bool show_back,
                        lv_event_cb_t back_cb);
void pin_badge(lv_obj_t* parent, int x, int y, const PinBadge& b, const BadgeSize& s);
void pin_badge(lv_obj_t* parent, int x, int y, const PinBadge& b);
void row_hint(lv_obj_t* parent, const char* text, int x, int y);

} // namespace ui
```

命名统一 snake_case（与 `domain` / `drivers` 一致）。落地后实测调用点：`pin_badge` **19 处**、`row_hint` **8 处**，分布在 8 个 App（`pinmap_app.cpp:48,50` 两处 + `dso/freq/i2c/power/pwm/uart/wireless` 各 2–3 处）。`build_top_bar` 仍是**零调用**（只有 `ui/ui.h:49` 声明 + `ui/ui.cpp:17` 定义）——按 AGENTS.md「死代码只提不改」保留接口不动手，要删是一次独立改动。`ui_common` 全仓库零残留（`grep -rn ui_common src/ sim/` 为空），`sim/sdl/README.md` 里的旧路径也同步改成 `src/ui/ui.cpp`。

---

## 7. 分层硬规则（可执行）

每条规则配一条可跑的检查式。**B1 落地 `tools/check_layers.py` 之后，R1–R6 由脚本自动检查，人工只 review R7。**

| 编号 | 规则 | 检查方式 |
|---|---|---|
| **R1** | `src/apps/` 内任何 App 不得 include 其它 App 的头 | 脚本：`apps/` 只允许 include `apps/<自己目录>/` |
| **R2** | `src/domain/` 不得 include Arduino / Wire / esp_* / driver/* | 脚本：`domain/` 只允许 `domain/` |
| **R3** | `src/hal/` 与 `src/drivers/` 不得 include `<lvgl.h>` / `<TFT_eSPI.h>` / `<CST816T.h>` | 脚本，白名单 `hal/display.h`、`hal/display.cpp`、`drivers/panel_st7789.cpp`、`drivers/touch_cst816t.cpp` |
| **R4** | `AppManager::instance` 只允许在 `src/shell/`、`src/main.cpp`、`src/app/app_manager.cpp`、`sim/` | 脚本 + `grep -rn 'AppManager::instance' src/` |
| **R5** | `BLEDevice` / `BLEServer` / `BLECharacteristic` / `BLE2902` 只允许在 `src/drivers/ble_link.cpp` | 脚本 |
| **R6** | 禁止 `"../` 相对 include（跨模块走 `-I src` 的绝对风格） | 脚本；`grep -rn '#include "\.\./' src/` |
| **R7** | 模块公开头只暴露值类型或不透明句柄，不泄漏第三方类型 | 人工 review：头文件的 `#include` 只允许标准库 + 本项目头 |

### 7.1 挂到构建

```ini
; platformio.ini —— 只加这一行
extra_scripts = pre:tools/check_layers.py
```

`check_layers.py` 既当 PIO pre 脚本（检测到 `Import` 存在时注册 pre 钩子），又当独立 CLI（`python tools/check_layers.py`）。全文见**附录 A**。

**分阶段启用**（避免脚本一上线就红一片、然后被注释掉）：

| 批次 | 启用规则 | 依据 |
|---|---|---|
| B1 | R6（`../`）、R4（导航单例） | 本轮实测：现有代码在这两条上有 7 条违规（6 处 `../` + 1 处 `AppManager::instance`） |
| B3 | R4 | Home 改用 `AppContext::nav` 后违规归零 |
| B4c | R5 | BLE 类型收进 `ble_link.cpp` 后归零 |
| B6 | R1、R2、R3、R7 | 目录全部到位后一次性开启 |

本轮实测基线：附录 A 的脚本在现有代码上全规则启用报 **24 条**违规 —— 6 处 `../` include（`home_app.cpp:17`、`power_app.cpp:5,6`、`tool_apps.cpp:6,7`、`display.cpp:7`）、1 处 `AppManager::instance`（`home_app.cpp:196`）、17 处 BLE 第三方类型（`ble_uart_service.h` 9 处、`.cpp` 8 处）。这些正是第 2 节 P3/P5/P6/P10 的量化形态。

### 7.2 规则为什么只留这七条

- 不写"apps 应该薄"这类无法验证的话。
- 每条都能落成一段确定性的代码检查，才能在 code review 之外自动拦截。
- 白名单显式列出（`LVGL_ALLOW`、`BLE_ALLOW`），不设"合理例外" —— 例外一旦需要解释，规则就废了。

### 7.3 R5 完成后的串口互斥

`Serial` 只有一个物理 UART，但现状有两个消费者：

| 消费者 | 位置 | 行为 |
|---|---|---|
| UART 工具 App | `tool_apps.cpp:232-236` 的 `onLoop` | `while (Serial.available())` + `readStringUntil('\n')` → textarea |
| BLE 桥接 | `ble_uart_service.cpp:53-58` | `readStringUntil('\n')` → `txChar_->notify` |

两者同时开时，谁先读谁吃掉整行，另一个永远收不到 —— 这是现存缺陷，不是本轮引入的新问题。`services::serial_router` 用"后来者抢占"语义解决：

```
App 进 UART 界面      → serial_router_claim(UartTool) → true
用户在 UART 界面开 BLE 桥 → serial_router_claim(BleBridge) → true，UartTool 后续 available() 返回 0
用户退出 UART 界面    → serial_router_release(UartTool)（不影响 BleBridge 持有）
```

`claim` 返回 false 时 App 在界面上显示"串口被 BLE 桥接占用"，而不是静默收不到数据。

---

## 8. App 目录结构规范

### 8.1 标准形态

```
src/apps/pwm/
├── pwm_app.h        # 只声明 App& pwm_app();
└── pwm_app.cpp      # 界面 + 交互 + 本 App 状态
```

`pwm_app.h` 全文就是：

```cpp
#pragma once
#include "app/app.h"
App& pwm_app();
```

**为什么保留工厂函数而不直接暴露类**：`catalog.cpp` 的表项需要 `App* (*factory)()` 形式；工厂函数同时保证单例语义（`static PwmApp app;` 在函数内）。

### 8.2 拆分判据（什么时候开子文件）

| App 行数 | 结构 |
|---|---|
| ≤ 250 行 | 单 `xxx_app.cpp`（现状 9 个 App 全部适用；最大是 `home_app.cpp` 215 行，拆出来后 `HomeApp` 类体约 170 行） |
| 251–600 行 | `xxx_app.cpp`（生命周期 + 状态）+ `xxx_view.cpp`（纯 `lv_*` 构建）+ `xxx_view.h` |
| > 600 行 | 再拆 `xxx_ctrl.cpp`（交互逻辑，不碰 `lv_*`） |

拆分线定在 250 行，依据是现状观察：`power_app.cpp` 185 行、`tool_apps.cpp` 里最大的 `PwmApp` 约 140 行，都在单文件可读范围内；而 669 行的 `tool_apps.cpp` 已是公认难 review。**不预先拆**：给 58 行的 `pinmap_app` 造 view/ctrl 两个文件是纯增负。

### 8.3 匿名 namespace 规则

每个 `xxx_app.cpp` 内部：

```cpp
#include "pwm_app.h"
#include "ui/ui.h"
#include "drivers/pwm_out.h"
#include "assets/icons.h"

namespace {

class PwmApp : public App { /* ... */ };

} // namespace

App& pwm_app() {
    static PwmApp app;
    return app;
}
```

三条硬性约定：

1. **App 类一律在匿名 namespace 内**，只通过工厂函数暴露 —— 防止别的 App 直接 include 类定义。
2. **单例访问器 `static PwmApp& instance()`** 保留（现状 8 个 App 有：`home_app.cpp`、`power_app.cpp` 各 1，`tool_apps.cpp` 里 6 个；`pinmap_app.cpp` 只有文件级 `pinmap_app()` 函数、没有 `instance()`），但只在本 TU 内可见。
3. **`name()` 返回值逐字节不变**（见 3.3 硬约束）。

---

## 9. catalog 与导航

### 9.1 现状的三个耦合点

| 耦合 | 位置 | 迁移后 |
|---|---|---|
| Home 认识全部 App | `home_app.cpp:14-21`（8 个 include）+ `:45-49`（`kTargets`） | Home 只 include `catalog.h` + `app_context.h` |
| 菜单项与目标 App 两张表 | `home_app.cpp:32-43`（`kMenu`）vs `:45-49`（`kTargets`） | 一张 `kAppCatalog` + 一张 `kMenuAliases` |
| 注册表在头文件里定义数组 | `app_registry.h:12-22` | `catalog.cpp` 内 `const` 数组 + `extern` 声明 |

### 9.2 Home 迁移后的样子

```cpp
// src/apps/home/home_app.cpp（节选）
#include "home_app.h"
#include "app/app_context.h"
#include "catalog.h"
#include "domain/menu_model.h"
#include "ui/ui.h"
#include "assets/icons.h"

namespace {

class HomeApp : public App {
public:
    const char* name() const override { return "HOME"; }
    void set_context(const AppContext* ctx) override { ctx_ = const_cast<AppContext*>(ctx); }

    void onEnter() override {
        // ... 布局代码不变，用 domain::menu_cell_rect(i) 代替手算坐标 ...
        int n = 0;
        const AppEntry* items = catalog_menu_items(&n);
        for (int i = 0; i < n && i < kMaxCells; i++) {
            // cell 点击 → ctx_->nav.push((uint8_t)items[i].id, ctx_->self)
        }
    }

private:
    const AppContext* ctx_ = nullptr;
    int entry_index_[kMaxCells] = {};   // 每个格子对应的菜单项下标
};

} // namespace
```

点击回调不再 `AppManager::instance().push(*kTargets[idx])`，而是：

```cpp
static void click_cb(lv_event_t* e) {
    HomeApp& self = instance();
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= kMaxCells) return;
    int n = 0;
    const AppEntry* items = catalog_menu_items(&n);
    int item = self.entry_index_[idx];
    if (item < 0 || item >= n) return;
    self.ctx_->nav.push((uint8_t)items[item].id, self.ctx_->self);
}
```

### 9.3 上下文怎么传进 App

`App` 基类加一个默认空实现的虚函数：

```cpp
class App {
public:
    virtual const char* name() const = 0;
    virtual void onEnter() = 0;
    virtual void onExit() {}
    virtual void onLoop(uint32_t now_ms) { (void)now_ms; }
    // 需要导航的 App 覆盖它；不需要的走默认空实现（编译器内联掉，零成本）。
    virtual void set_context(const AppContext* ctx) { (void)ctx; }
    virtual ~App() = default;
};
```

`AppManager::push()` 无条件 `app.set_context(&ctx_)`。9 个 App 里**只有 Home 覆盖它** —— 其余 App 只通过服务通信，不导航。

**为什么不用 `dynamic_cast<ContextAware*>`**：`dynamic_cast` 需要 RTTI，虽然当前 `platformio.ini` 没关 `-fno-rtti`，但为省 Flash 与二进制体积，虚函数 + 默认空实现更划算，且不需要额外基类。

### 9.4 导航状态机

现状 `AppManager`（`app_manager.cpp:13-111`）的语义完整保留，仅把 `App&` 换成 `AppId`：

| 现状 | 目标 |
|---|---|
| `start(App& home)` | `start(AppId home)` → `catalog_find(home)->factory()` |
| `push(App& app)` | `push(AppId id)` |
| `pop()` | `pop()`（不变） |
| `current()` 返回 `App*` | `current()` 返回 `App*`（sim 的 dump 需要） |

`stack_` 从 `std::vector<App*>` 改为 `App* stack_[4]` + `int depth_`（预算见 13.1）。

---

## 10. App 规格表

**9 个 `AppId`**（`Home`/`PinMap`/`Power`/`Pwm`/`Uart`/`I2c`/`Dso`/`Freq`/`Wireless`，与 6.4 的枚举一致），**10 个主菜单入口**（多出来的 `Voltmeter`、`Device` 是 `kMenuAliases` 别名，指向 `Power`、`PinMap`）。"副作用"指进入 / 退出时对外部世界的动作，迁移时必须逐项保持。

| AppId | 文件 | `name()` | 菜单标签 | 依赖 | 进入副作用 | 退出副作用 | 计时器 / 节流 |
|---|---|---|---|---|---|---|---|
| `Home` | `apps/home/home_app.cpp` | `"HOME"` | 不进菜单 | `catalog`、`domain/menu_model`、`ui` | 无 | 无 | 无 |
| `PinMap` | `apps/pinmap/pinmap_app.cpp` | `"Pin Map"` | `"Pin Map"` / `"Device"` | `ui` | 无 | 无 | 无 |
| `Power` | `apps/power/power_app.cpp` | `"DC POWER"` | `"DC POWER"` / `"Voltmeter"` | `services/ina`、`drivers/digipot`、`drivers/gpio_out`、`ui` | `ina.set_sampling(true)`；`gpio_out.power_set(false)` | `set_sampling(false)`；`lv_group_del` | `onLoop` 内 `div>=20` 近似 100ms（`:65-70`） |
| `Pwm` | `apps/pwm/pwm_app.cpp` | `"PWM OUT"` | `"PWM OUT"` | `drivers/pwm_out`、`ui` | 无 | `pwm_out::stop()`（`:71`） | 参数变化才写 LEDC（`:86`） |
| `Uart` | `apps/uart/uart_app.cpp` | `"UART"` | `"UART"` | `hal/serial`、`services/serial_router`、`ui` | `serial_router_claim(UartTool)` | `serial_router_release` | `onLoop` 每帧读（`:232`） |
| `I2c` | `apps/i2c/i2c_app.cpp` | `"I2C SCAN"` | `"I2C SCAN"` | `drivers/i2c_scanner`、`ui` | 无 | 无 | 扫描一次（手动触发） |

> `I2C SCAN` 扫的是**板侧排针的第二路 I2C**（SDA=GPIO7 / SCL=GPIO6），与触摸+INA226 那条（18/21）不是同一条总线，所以它走 `drivers/i2c_scanner` 而不是 `hal/i2c_bus`。总线引脚常量收进 `hal/pins.h` 的 `I2C_SCAN_SDA` / `I2C_SCAN_SCL`。
| `Dso` | `apps/dso/dso_app.cpp` | `"Simple DSO"` | `"Simple DSO"` | `hal/adc_stream`、`ui` | `hal::adc::start(ADC_PIN_B, 20000)` | `hal::adc::stop()` | 每帧采 16 点；每 2 帧画一次（`kDrawEveryNFrames`） |
| `Freq` | `apps/freq/freq_app.cpp` | `"FRE Count"` | `"FRE Count"` | `drivers/pulse_counter`、`domain/freq_measure`、`ui` | `pulse_counter::start()` | `pulse_counter::stop()`（`:542`） | 125ms 读一次（`:506`） |
| `Wireless` | `apps/wireless/wireless_app.cpp` | `"BLE UART"` | `"BLE UART"` | `services/ble_uart`、`ui` | `set_text_sink(sink)` | `set_text_sink(nullptr)`（`:641`） | 服务侧 100ms 采样 |

### 10.1 迁移时必须逐字节保持的字符串

| 字符串 | 出处 | 谁依赖 |
|---|---|---|
| `"HOME"` | `home_app.cpp:65` | `verify.sh:196`、`sim_main.cpp:144` |
| `"Pin Map"` | `pinmap_app.cpp:30` | 同上（`strcasecmp` 匹配 `"PIN MAP"`） |
| `"DC POWER"` | `power_app.cpp:18` | 同上 |
| `"PWM OUT"` | `tool_apps.cpp:24` | 同上 |
| `"UART"` | `tool_apps.cpp:172` | 同上 |
| `"I2C SCAN"` | `tool_apps.cpp:269` | 同上 |
| `"Simple DSO"` | `tool_apps.cpp:377` | 同上 |
| `"FRE Count"` | `tool_apps.cpp:510` | 同上 |
| `"BLE UART"` | `tool_apps.cpp:596` | 同上 |
| `"BLE UART service started"` | `ble_uart_service.cpp:42` | `verify.sh:69` |
| `"INA226 ready"` | `ina_service.cpp:33` | `verify.sh:64` |
| `"[BOOT] Exlink starting"` / `"[BOOT] setup done"` | `main.cpp:108,129` | 上板冒烟时人工看串口（`verify.sh` 不 grep 这两条，只 grep `:63` 与 `:69` 的两条） |
| `"[sim] -> %s"` | `sim_main.cpp:277` | `verify.sh` 各 App 断言 |

**这批字符串就是"行为零变化"的判定面**。任何迁移如果改了其中一条，对应断言会静默少跑（`grep` 找不到 → 走 `fail` 分支，但可能整段被跳过），而不是给出一条明确的编译错误。

---

## 11. 外壳

### 11.1 目标 `main.cpp`（≤ 60 行）

```cpp
/**
 * Exlink 固件入口
 * 职责：串口 → 硬件初始化 → 开机动画 → 服务启动 → 主循环移交。
 * 所有业务在 src/apps/，硬件抽象在 src/hal/ 与 src/drivers/，外壳只做组合。
 */
#include <Arduino.h>
#include "hal/display.h"
#include "hal/buzzer.h"
#include "hal/i2c_bus.h"
#include "hal/perf.h"
#include "shell/boot.h"
#include "shell/wiring.h"
#include "app/app_manager.h"

void setup() {
    Serial.begin(115200);
    Serial.println("[BOOT] Exlink starting");

#if defined(EXLINK_PERF)
    hal::perf::begin();
#endif

    hal::i2c_bus::ensure();     // 触摸与 INA 共用，必须在 display 之前
    hal::buzzer::init();
    hal::display::init();

    shell::boot::run();         // 开机动画；结束时 nav.start(AppId::Home)
    shell::wiring::init_services();

    Serial.println("[BOOT] setup done");
}

void loop() {
    hal::perf::frame_begin();

    uint32_t next_ms = lv_timer_handler();
    uint32_t now = millis();

    hal::perf::app_begin();
    AppManager::instance().loop(now);
    hal::perf::app_end();

    hal::buzzer::tick();

    // 让出 CPU：lv_timer_handler 已算好下个定时器何时到期。
    // 上限 5ms（触摸 8ms 轮询，睡太久手感发钝），至少 1ms（保证 FreeRTOS 能切走）。
    // delay 放在 frame_end 之前，perf 的 frame 时间才包含睡眠，fps 是真实循环频率。
    if (next_ms == 0) next_ms = 1;
    if (next_ms > 5) next_ms = 5;
    delay(next_ms);

    hal::perf::frame_end();
}
```

### 11.2 `src/shell/boot.h` / `boot.cpp`

```cpp
// boot.h
#pragma once
namespace shell { namespace boot {
void run();     // 一次性：构建开机动画，2s 闸门结束后 nav.start(AppId::Home)
} }
```

搬家来源：`main.cpp:24-104`（`anim_set_x` / `anim_set_y` / `boot_then_home`，共 81 行，其中非空 72 行）。`EXLINK_START_DSO` 宏语义原样保留在闸门回调里：

```cpp
lv_timer_t* gate = lv_timer_create([](lv_timer_t* t) {
    lv_timer_del(t);
    navigator().start(AppId::Home);
#if defined(EXLINK_START_DSO)
    // 仅用于性能实测：直接进示波器界面（有持续刷新的最重场景）。
    // 不定义这个宏时行为完全不变。
    navigator().push(AppId::Dso);
#endif
}, 2000, nullptr);
lv_timer_set_repeat_count(gate, 1);
```

### 11.3 `src/shell/wiring.h` / `wiring.cpp`

```cpp
// wiring.h
#pragma once
namespace shell { namespace wiring {
void init_services();     // 注册 2 个常驻服务 + begin（全部非阻塞）
} }
```

```cpp
// wiring.cpp
#include "wiring.h"
#include "app/app_manager.h"
#include "services/ina.h"
#include "services/ble_uart.h"

namespace shell { namespace wiring {
void init_services() {
    AppManager::instance().register_service(&services::ina());
    AppManager::instance().register_service(&services::ble_uart());
    services::ina().begin();
    services::ble_uart().begin();
}
} }
```

**为什么要单独一个文件**：`main.cpp` 与 `sim/sdl/sim_main.cpp` 各有一份相同的 4 行注册代码（`main.cpp:124-127`、`sim_main.cpp:301-304`）。抽到 `shell::wiring` 后，仿真器直接复用固件的装配逻辑，不再有第二份真相源。

### 11.4 `sim/sdl/sim_main.cpp` 的对应改动

| 现状 | 目标 |
|---|---|
| `:30` `#include "app/app_registry.h"` | `#include "catalog.h"` |
| `:143` `for (App* a : app_registry::apps)` | 遍历 `kAppCatalog[0..kAppCatalogCount)` |
| `:275` `apps[i + 1]`（越界！） | `kAppCatalog[i + 1].id`，且循环上界改成 `kAppCatalogCount - 1` |
| `:301-304` 手写注册 | `shell::wiring::init_services()` |
| `:134` `AppManager::instance().start(home_app())` | `navigator().start(AppId::Home)` |

`goto_app(name)`（`:142-152`）改为先 `catalog_find_by_name(name)`，再按 `entry->id` 导航。`dump`（`:198-206`）用 `navigator().current_name()`。

---

## 12. 错误处理与降级矩阵

统一 `Status` 枚举，只在有意义的层级引入（不给每个函数套 `Status`）：

```cpp
// 只在 drivers / services 的公开头出现
enum class Status : uint8_t {
    Ok = 0,
    NoDevice,       // 探测无应答
    BusError,       // I2C/UART 传输失败
    NotReady,       // 依赖未初始化
    Busy,           // 资源被占用（如串口被另一消费者持有）
    Timeout,
};
```

| 失败点 | 目标行为 | 落地状态 |
|---|---|---|
| I2C 总线起不来 | `hal::i2c_bus::ensure()` 返回 false → `wiring` 记一条日志，触摸与 INA 都进入降级 | **未做**：`ensure()` 返回 void 不上报结果。ESP32 的 `Wire.begin` 恒返回 true，返回值没有信息量，按「不写无效防御」跳过 |
| INA226 未找到 | `tick` 每 3 s 重试，状态通过 `Ina::ready()` 查询 | **已做**：`Ina::ready()` 可查，`verify.sh` 的 `INA226 ready` 断言覆盖正常路径 |
| INA 读取失败 | `read_once()` 检查返回值，失败保持上次有效值 | **未做**：INA 库的 `getBusMilliVolts()` 没有错误码出口，要判错得改用 `readRegister` 自行换算，属独立改动 |
| BLE 初始化失败 | `ble_link::init()` 返回 bool，失败时 `BleUart::begin()` 记日志并跳过 | **已做** |
| BLE 断连 | `reconnect_at_ms_ = now + 500`，到点 `start_advertising()`，期间不停帧 | **已做**：`delay(500)` 已删 |
| 串口被另一消费者持有 | `serial_router_claim()` 返回 false | **与设计不同**：`claim()` 保持「后来者抢占、恒返回 true」，互斥表现为「前者收不到数据」而不是「前者拿到拒绝信号」。V38 断言的正是这个可观察行为 |
| PWM 频点非法 | `pwm_out::start()` 校验后返回 false | **已做**：`freq_hz == 0` 或 `duty_pct == 0` 走 `stop()`；`freq_hz > 312500`（8 位分辨率下 LEDC 上限 80 MHz / 2^8）或 `duty_pct > 100` 直接返回 false，不落到外设 —— LEDC 超限不报错，只会静默退回内部默认频点，输出与输入不一致；`set_duty()` 同样校验 |
| ADC 采样越界 | `domain::adc_to_volts()` 钳位在 `[0, 3.3]` | **已做**：`dso_app` 只统计整数码值（`maxCode`/`minCode`），换算全走 `domain::adc_to_volts()`；上界钳位在 domain，U11 钉住 |
| 导航栈溢出 | `push()` 校验上限，超出记日志并忽略 | **已做**：`depth_ >= kMaxDepth` 静默忽略，V39 断言连压 8 次仍 `depth=4` |

> `enum class Status` 本身没有落地：实际错误传递走的是各模块的 `bool` 返回值 + `valid` 标记，
> 再套一层统一 `Status` 枚举在当前规模只增加样板。这张表保留作失败点清单与降级约定，状态列如实标注。

### 12.1 返工记录（2026-11-28：把"文档说已落地、代码没接上"的四处补齐）

施工后的代码自审发现四处 domain 模块只写了没接线，外加一个**回归**（占空比被换算两次）。均已修复：

| # | 位置 | 症状 | 修法 |
|---|---|---|---|
| 1 | `src/apps/pwm/pwm_app.cpp` onLoop | App 先 `map(duty,0,100,0,255)` 再交给驱动，驱动的 `raw_duty()` 又按百分比换一次 → 输入 50% 算出 323，被 8 位硬件饱和成 255，**约 39% 以上全部饱和**。基线 `src/main.cpp:198-204` 只 map 一次，是重构引入的回归 | App 只做 `constrain(...,0,100)`，换算收进 `domain::duty_pct_to_raw8()` 一处；`start/set_duty` 返回 false 时立即 `stop()`，并记下参数避免每帧重试 |
| 2 | `src/apps/freq/freq_app.cpp:62` | 仍写 `read_and_reset() * 8`，`domain::freq_measure` 是死代码 | 改调 `domain::pulses_to_hz()`，窗口从驱动里彻底消失 |
| 3 | `src/apps/home/home_app.cpp:52-58` | 本地 `COLS/CELL_W/.../PANEL_H` 与 `domain::menu_model` 重复定义，menu_model 是死代码 | 删本地常量，格子尺寸/坐标取 `domain::menu_cell_rect(i)`（绝对屏坐标，减去 panel 原点后作子对象坐标） |
| 4 | `src/apps/dso/dso_app.cpp:121-122` | 自己算 `maxValue/4095.0f*3.3f`，无钳位 | 统计改整数码值，换算走 `domain::adc_to_volts()`（含 `[0,3.3]` 钳位） |

回归验证（本次全部重跑）：

- `python tools/check_layers.py` → 82 files / 202 includes / 0 violations
- `bash tests/host/run.sh` → **68 checks, 0 failures**（新增 U11 ADC 钳位、U12 占空比单次换算）
- `bash sim/sdl/verify.sh` → **32 项全绿**（`频率计读数 1032Hz`、`示波器有波形`、`功率计链路` 均通过）
- `pio run -e esp32s3` → SUCCESS，RAM 60,972 B / Flash 1,324,638 B

> 教训：`verify.sh` 的 32 项只覆盖"界面画出来了、数值非零"，覆盖不到"数值单位对不对"。
> 占空比这类回归只能靠 host 单测钉住纯换算（U12），所以这类系数一律下沉到 `domain`。

### 12.2 返工记录（2026-11-28 晚：主菜单流畅度）

用户反馈"菜单不够流畅"。查下来三件事，全部落在**整块重绘**上：

| # | 位置 | 症状 | 修法 |
|---|---|---|---|
| 1 | `src/domain/menu_model.h` | 3 列 × 88 宽排 10 项 = 4 行，第 10 项在 y=238 已超出 236 高的面板 → 必须滚动才够得着 | 改 4 列（`kMenuCellW` 66、`kMenuColStep` 70），10 项压进 3 行，一屏铺满 |
| 2 | `src/apps/home/home_app.cpp:49` | 面板保留 `LV_OBJ_FLAG_SCROLLABLE`。LVGL 8 的 `lv_obj_scroll_by` 会让**被滚对象整块失效**：面板 280×236 = 66,080 px，40MHz SPI、16bpp 下 0.4 µs/px → 单帧光传输 26.4 ms，拖动时每帧都付 | 显式 `lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE)`；标签降为 `lv_font_montserrat_10`（4 列内容区仅 62 px，12px 下 "Simple DSO" 要 58 px 会折行溢出）。图标按对象居中摆仍然"歪"：这些 60×60 PNG 的图案本身偏画布中心右 / 下各约 8 px（zoom 188 折算到 44 尺寸后），所以 `set_pos` 补 (-8, -3)：横向拉回格子中线，纵向给标签让位。实测图案质心从 "比格子中线右 8~11 px" 收到 ±3 px |
| 3 | `src/app/app_manager.cpp` `pressing_cb` | 界面里再没有可滚对象后，LVGL 8 的 `indev_proc_release()` 只看"这次有没有滚动过对象"来决定发不发 `CLICKED`。手指在格子上纵向蹭一下再松手 → 照样补发 `CLICKED` → 直接跳进某个 App | 屏幕上加 `PRESSED`/`PRESSING` 两个回调：位移 > 12 px 且纵向为主 → `lv_indev_wait_release()` 吞掉这次触摸（横向留给返回手势） |

顺带修掉一个测量偏差：`src/apps/freq/freq_app.cpp` 原来用固定 125 ms 窗口换算，而主循环按帧推进（仿真下 8×16 ms = 128 ms），读数系统性偏高 2~5%（实测 1032~1064 Hz vs 输入 1000 Hz）。改成用**实测窗口** `pulses_to_hz(count, now_ms - lastReadMs_)`，并给首次进入补时间基准，读数 992~1000 Hz。

仿真侧新增可量化的回归断言（不靠肉眼看截图）：

- `sim/sdl/shim/hal_display_sdl.cpp`：flush 回调和 `g_flushedPx`，导出 `sim_flushed_px()`；`sim/sdl/sim_main.cpp` 退出时打印 `[perf] flushed_px=N frames=M`（`EXLINK_FLUSH_TRACE=1` 可逐块打印失效区域）
- `sim/sdl/shim/sim_autopilot.cpp` 新增 `home-drag`：在主菜单网格上纵向拖两次
- `sim/sdl/verify.sh` 新增 2 项：`flushed_px < 150000`（两次拖动若滚动面板，每帧至少 66,080）、拖动后仍停在主菜单

实测（仿真，快进模式固定 16 ms 步进）：

| 场景 | `flushed_px` | 说明 |
|---|---|---|
| 停在主菜单 100 帧 | 76,800 | 正好一次满屏（320×240），静态界面零重绘 |
| 主菜单纵向拖两次 | 96,864 | 76,800 + 4 个格子的按下态（66×76），**无整块重绘** |
| 进子页 → 滑回 → 再滑 | 585,843 | 进出各一次满屏 + 子页自身绘制 |

回归验证（本次全部重跑）：

- `bash tests/host/run.sh` → **68 checks, 0 failures**
- `python tools/check_layers.py` → 82 files / 202 includes / 0 violations
- `bash sim/sdl/verify.sh` → **34 项全绿**
- `pio run -e esp32s3` → SUCCESS；`-t upload --upload-port COM4` → 653.43 kB 写入、`Hash of data verified.`

> 教训：这次能定位，是因为把"重绘像素"变成了可断言的数字。之前 `verify.sh` 只断言"画出来了、数值非零"，
> 掉帧完全测不出来。凡是"手感"类问题，先找到能变成数字的那个量（这里是 flush 面积）。

---

## 13. 资源预算

基线：`.pio/build/esp32s3/firmware.bin` = **1,344,144 B**；分区 `factory` 15 MB，余量充裕。

### 13.1 RAM 增量估算

| 变更 | 增量 | 说明 |
|---|---|---|
| `std::vector<App*>` → `App* [4]` | **−32 B** | 两个 vector（`stack_`、`services_`）各自去掉堆与 capacity 字段；`services_` 改为 `BackgroundService* [2]` |
| `InaData`（4×12/16 字符 = 52 B）→ `InaSample`（4×float + bool + u32 = 24 B） | **−28 B** | 字符串移到 `domain::fmt` 的调用方栈上 |
| `AppContext` 单例（3 函数指针 + 1 void* + 2 函数指针） | **+40 B** | 全局一份 |
| `kAppCatalog[]`（9 × 6 指针 + 1 枚举 ≈ 9 × 32 = 288 B，const 在 Flash） | +0 RAM | `const` 数组进 `.rodata` |
| `SpscRing` 静态存储（`uint8_t buf[256]`） | **+256 B** | BLE 接收缓冲，取代 `String rxValue` 的堆分配 |
| `domain::Every` × 2（`Ina`） | **+32 B** | 8 B × 2 = 16 B，对齐后 32 B |
| `digipot::value_` 等 driver 状态 | **+8 B** | |
| 免堆化的 `String` 消除（`readStringUntil`） | **−约 200 B 峰值** | 崩栈风险下降 |
| **合计** | **≈ +276 B** | 目标 ≤ +0.6 KB（614 B），达标 |

### 13.2 Flash 增量估算

| 变更 | 增量 | 说明 |
|---|---|---|
| 新增 8 个 driver 的薄封装 | +约 1.2 KB | 每层只是转发 + 参数校验 |
| `domain` 纯函数（units/fmt/convert/freq） | +约 1.0 KB | `snprintf` 调用点从服务搬到 UI，总量不变 |
| catalog 表 + 查找函数 | +约 0.6 KB | |
| 删除 `app_registry.h` 的 ODR 副本、菜单双表 | **−约 0.4 KB** | 局部变量与重复常量消失 |
| 新注释（`//` 与 `/* */`） | +0 | 不进 Flash |
| **合计** | **≈ +2.4 KB** | 超出自定目标 2 KB，属可接受范围（分区 15 MB，实测已用 1,344,144 B ≈ 8.5%）。绝对上限写进 B6 checklist：`firmware.bin` ≤ 1,346,602 B（= 1,344,144 + 2,458）。若需压回 2 KB 以内，把 `domain::fmt` 的 `snprintf` 换成定点格式化可省约 0.8 KB |

### 13.3 帧预算（60 fps = 16.67 ms）

| 阶段 | 现状（`docs/performance-optimization.md`） | 目标 |
|---|---|---|
| LVGL 软件渲染 | ≈ 9.1 ms | 不变 |
| SPI flush | ≈ 2.56 ms/次（40 行缓冲） | 不变 |
| App `onLoop` | ≈ 1.0 ms | ≤ 1.2 ms（导航多一层间接调用） |
| 服务 `tick` | INA 0.3 ms / 100ms；BLE 视流量 | 不变（`delay` 移除后更稳） |
| 按键扫描 | 已并入 LVGL indev | 不变 |

**判定**：`hal::perf::report()` 打印的 `app=` 字段在 B6 后 ≤ 1.2 ms。

---

## 14. 构建系统

### 14.1 仿真器：从手工枚举改为自动发现（**B1 第一件事**）

现状 `sim/sdl/build.sh:121-135` 手工列 12 个工程源文件 + 1 个第三方（`lib/INA-master/src/INA.cpp`），`:142-153` 手工列 10 个 shim 文件。任何目录搬动都会立刻编译失败。

目标：

```bash
# ---------------- [2/4] 工程真实源码 ----------------
echo "[2/4] 编译工程源码（自动发现 src/**）..."
# 三个文件在仿真里由替身接管，必须按文件名排除，否则与 shim 重复定义符号：
#   src/main.cpp         -> sim/sdl/sim_main.cpp
#   src/hal/display.cpp  -> sim/sdl/shim/hal_display_sdl.cpp
#   src/hal/perf.cpp     -> 无替身：仿真器自带计时（hal_display_sdl.cpp:149）
# 按 basename 匹配，B2/B6 搬目录后不用改这里。
SIM_REPLACED=(main.cpp display.cpp perf.cpp)

SRC_LIST=()
while IFS= read -r -d '' f; do
  base="${f##*/}"; skip=0
  for ex in "${SIM_REPLACED[@]}"; do
    if [ "$base" = "$ex" ]; then skip=1; break; fi
  done
  [ "$skip" = 0 ] && SRC_LIST+=("$f")
done < <(
  find "$ROOT/src" -type f \( -name '*.cpp' -o -name '*.c' \) -print0 | sort -z
)
# 第三方库不参与目录发现：它不是工程的 src/，也不保证可全量编译
SRC_LIST+=("$ROOT/lib/INA-master/src/INA.cpp")
for s in "${SRC_LIST[@]}"; do
  compile_one "$s" "${CXXFLAGS[@]}"
done

# ---------------- [3/4] 仿真层 ----------------
echo "[3/4] 编译仿真层（硬件替身 + SDL 显示后端 + 入口）..."
SHIM_LIST=()
while IFS= read -r -d '' f; do SHIM_LIST+=("$f"); done < <(
  find "$HERE/shim" "$HERE/sim_main.cpp" -maxdepth 2 -type f \( -name '*.cpp' -o -name '*.c' \) -print0 | sort -z
)
for s in "${SHIM_LIST[@]}"; do
  compile_one "$s" "${CXXFLAGS[@]}"
done
```

`sort -z` 让编译顺序稳定（`find` 的顺序随文件系统变化），增量构建与 diff 才可复现。`compile_one`（`build.sh:82-106`，分派在 `:92-105`）已按后缀分派 `CC`/`CXX`，`main_png.c` 落进 `assets/` 后仍按 C 编译，无需额外处理。

**不排除会怎样**（B1 实跑的报错原文）：`src/hal/display.cpp` 编不过，`fatal error: 'TFT_eSPI.h' file not found`；`main.cpp` 与 `sim_main.cpp` 抢 `setup()`/`loop()`，链接期 `multiple definition`。这类报错指向库路径或链接器，排查方向全错，所以排除表必须写进脚本注释。

**`find` 那行不能折行**（CRLF 文件的坑）：把 `\( ... \)` 拆到两行后，行尾的 CR 会粘在 `\)` 后面，`find` 报 `invalid expression; expected to find a ')' but didn't see one`。

**为什么这一步必须先于任何目录搬动**：B2 一开始拆 `tool_apps.cpp`，手工列表就有 6 个路径失效，且报错是"找不到文件"而不是"少了一个 App 的符号"，排查方向错。

### 14.2 固件：`platformio.ini` 只加一行

PIO 递归发现 `src/`（含子目录），`main_png.c` 移入 `src/assets/` 后照样编译。唯一新增：

```ini
extra_scripts = pre:tools/check_layers.py
```

### 14.3 构建三目标

| 目标 | 命令 | 产物 | 用途 |
|---|---|---|---|
| 固件 | `pio run -e esp32s3` | `.pio/build/esp32s3/firmware.bin` | 上板 |
| 仿真器 | `bash sim/sdl/build.sh` | `sim/sdl/out/exlink_sim.exe` | PC 上跑全流程 |
| host 单测 | `bash tests/host/run.sh` | 返回值 | `domain` 纯逻辑验证 |

三者互不依赖，可并行。

---

## 15. 迁移映射表

行数合计（`wc -l` 实测）：源文件 `.c/.cpp` 除 `main_png.c` 外 **2,070 行**，头文件 **499 行**，`src/main_png.c` **7,425 行**，总计 **9,994 行**。下表只映射有结构变动的文件，未列出的（`hal/buzzer.*`、`hal/perf.*`、`hal/pins.h` 等）原地保留。

| 现有位置 | 行数 | 目标位置 | 批次 |
|---|---:|---|---|
| `src/main_png.c` | 7425 | `src/assets/images.c`（纯 rename） | B6 |
| `src/ui.h` | 19 | `src/assets/icons.h`（纯 rename） | B6 |
| `src/main.cpp:24-104`（`anim_set_x/y`、`boot_then_home`） | 81 | `src/shell/boot.cpp` | B6 |
| `src/main.cpp:106-130`（`setup`） | 25 | `src/main.cpp`（瘦身）+ `src/shell/wiring.cpp` | B6 |
| `src/main.cpp:132-166`（`loop`） | 35 | `src/main.cpp`（瘦身，`tick(now)`） | B5 |
| `src/app/app_manager.h`（含事件码宏） | 64 | `src/app/app_manager.h` + `src/hal/input_events.h`（宏搬家） | B3 |
| `src/app/app_manager.cpp`（三条手势修复） | 116 | 原地保留，签名改 `AppId` | B3 |
| `src/app/app_registry.h` | 24 | 删除 → `src/app/catalog.h` + `src/app/catalog.cpp` | B3 |
| `src/app/app.h` | 28 | 加 `set_context`、`onLoop(now)`、`tick(now)` | B5 |
| `src/app/apps/home_app.h` | 4 | `src/apps/home/home_app.h` | B5 |
| `src/app/apps/home_app.cpp:14-21`（8 条 include，其中 `:18-20` 是 3 个 App 头、覆盖 8 个 App） | 8 | 删除 `:18-20`，改 include `catalog.h` | B3 |
| `src/app/apps/home_app.cpp:25-50`（`MenuItem` 结构体 `:27-30` + `kMenu` `:32-43` + `kTargets` `:45-49` + `static_assert` `:50`） | 26 | 删除 → `catalog.cpp` 的 `kAppCatalog` + `kMenuAliases`；`static_assert` 改为 `kAppCatalog` 长度校验 | B3 |
| `src/app/apps/home_app.cpp:52-61`（布局常量 `COLS`/`CELL_W`/`CELL_H`/`COL_STEP`/`ROW_STEP`/`PANEL_X`/`PANEL_Y`/`PANEL_W`/`PANEL_H`） | 10 | `src/domain/menu_model.h` | B3 |
| `src/app/apps/home_app.cpp:196`（`AppManager::instance().push`） | 1 | `ctx_->nav.push(...)` | B3 |
| `src/app/apps/home_app.cpp` 其余（`HomeApp` 类体 + 图标声明） | 170 | `src/apps/home/home_app.cpp` | B5 |
| `src/app/apps/pinmap_app.h` / `.cpp` | 4 / 58 | `src/apps/pinmap/` | B2 |
| `src/app/apps/power_app.h` / `.cpp` | 4 / 185 | `src/apps/power/power_app.{h,cpp}` | B2 |
| `src/app/apps/power_app.cpp:22,160`（`digitalWrite`） | 2 | `drivers::gpio_out` | B4b |
| `src/app/apps/power_app.cpp:152-154`（`Wire` 写电位器） | 3 | `drivers::digipot` | B4b |
| `src/app/apps/power_app.cpp:164-166,168-169,180`（`potValue_` 错位） | 6 | `drivers::digipot` 内部同步 | B4b |
| `src/app/apps/power_app.cpp:56-70`（读 `InaData` 字符串） | 15 | 读 `InaSample`，`domain::fmt` 格式化 | B5 |
| `src/app/apps/tool_apps.h` | 9 | 拆为 6 个 `xxx_app.h` | B2 |
| `src/app/apps/tool_apps.cpp:20-161`（`PwmApp`） | 142 | `src/apps/pwm/pwm_app.cpp` | B2 |
| `src/app/apps/tool_apps.cpp:71,78,88`（`ledcWriteChannel`） | 3 | `drivers::pwm_out::set_duty` | B4a |
| `src/app/apps/tool_apps.cpp:87`（`ledcAttachChannel`） | 1 | `drivers::pwm_out::start` | B4a |
| `src/app/apps/tool_apps.cpp:168-258`（`UartApp`） | 91 | `src/apps/uart/uart_app.cpp` | B2 |
| `src/app/apps/tool_apps.cpp:232-236`（`Serial` 直读） | 5 | `hal::serial::read_line` + `serial_router` | B4c |
| `src/app/apps/tool_apps.cpp:265-349`（`I2cApp`） | 85 | `src/apps/i2c/i2c_app.cpp` | B2 |
| `src/app/apps/tool_apps.cpp:356-496`（`DsoApp`） | 141 | `src/apps/dso/dso_app.cpp` | B2 |
| `src/app/apps/tool_apps.cpp:503-584`（`FreqApp` + `kPcntUnit`/`kFreqIntervalMs`） | 82 | `src/apps/freq/freq_app.cpp` + `domain/freq_measure.h` | B2 |
| `src/app/apps/tool_apps.cpp:542,547,553,566-577`（`pcnt_*`：3 处单行调用 + `startPcnt` 12 行配置块） | 15 | `drivers::pulse_counter` | B4a |
| `src/app/apps/tool_apps.cpp:592-667`（`WirelessApp`） | 76 | `src/apps/wireless/wireless_app.cpp` | B2 |
| `src/app/apps/tool_apps.cpp:637,641`（`setTextSink`） | 2 | `services::ble_uart::set_text_sink` | B4c |
| `src/app/services/ina_service.h:17-23`（`InaData` 字符串） | 7 | `src/domain/ina_sample.h`（`InaSample`） | B5 |
| `src/app/services/ina_service.h:48`（`kSampleIntervalMs`） | 1 | `domain::Every{100}` | B5 |
| `src/app/services/ina_service.cpp:17`（`Wire.begin`） | 1 | `hal::i2c_bus::ensure` | B4c |
| `src/app/services/ina_service.cpp:71-85`（格式化 + 积分） | 15 | `domain::ina_convert` + `domain::fmt` | B5 |
| `src/app/services/ina_service.cpp` 其余 | 70 | `src/services/ina.cpp` | B5 |
| `src/app/services/ble_uart_service.h:3-6`（BLE 头） | 4 | 删除 → `drivers::ble_link` | B4c |
| `src/app/services/ble_uart_service.h:31-45`（`BLEServerCallbacks` 继承） | 15 | 删除，PIMPL 收进 `ble_link.cpp` | B4c |
| `src/app/services/ble_uart_service.cpp:14-27`（三个回调） | 14 | `drivers::ble_link` 内部 | B4c |
| `src/app/services/ble_uart_service.cpp:29-43`（`begin`） | 15 | `drivers::ble_link::init` | B4c |
| `src/app/services/ble_uart_service.cpp:47-48`（`Serial.end/begin`） | 2 | `hal::serial::begin` | B4c |
| `src/app/services/ble_uart_service.cpp:52-69`（`tick` 两个 `delay`） | 18 | 状态机 + `SpscRing` | B4c |
| `src/hal/display.cpp:13-14`（`TFT_eSPI` / `CST816T` 实例） | 2 | `drivers::panel_st7789` / `drivers::touch_cst816t` | B4c |
| `src/hal/display.cpp:35-49`（`disp_flush_cb`） | 15 | `drivers::panel_st7789::push_area` | B4c |
| `src/hal/display.cpp:51-65`（`touchpad_read_cb` + 校准注释） | 15 | `drivers::touch_cst816t::read` | B4c |
| `src/hal/display.cpp:67-130`（`keypad_read_cb`，64 行） | 64 | `drivers::keys::scan` | B4c |
| `src/hal/display.cpp:132-135`（`onLvglTick`，1ms `lv_tick_inc`） | 4 | `drivers::keys` 或保留在 `hal/display.cpp`（见 ADR-04） | B4c |
| `src/hal/display.cpp:137-184`（`init`：引脚上拉/TFT/触摸/三驱动程序注册） | 48 | 拆给 `panel_st7789::init` / `touch_cst816t::init` / `keys::init`，`hal::display::init` 只做编排 | B4c |
| `src/hal/display.h:4`（`TFT_eSPI` 头） | 1 | 删除 | B4c |
| `src/hal/display.h:24`（`extern lv_indev_t* keypad_indev`） | 1 | `drivers::keys` 内部持有 | B4c |
| `src/hal/adc_stream.*` | 129 | 原地保留（语义微调：`start` 返回 `Status`） | B4a |
| `src/hal/buzzer.*` | 50 | 原地保留 | — |
| `src/hal/perf.*` | 155 | 原地保留 | — |
| `src/hal/pins.h` | 43 | 原地保留（`INA_SDA/SCL` 与 `TOUCH_SDA/SCL` 重复，加 `static_assert` 保持一致） | B4c |
| `src/ui/ui_common.h` / `.cpp` | 63 / 89 | `src/ui/ui.h` / `ui.cpp`，namespace `ui`，snake_case | B6 |
| `sim/sdl/build.sh:121-135` | 15 | `find` 自动发现 | B1 |
| `sim/sdl/sim_main.cpp:30,143,275,301-304`（`app_registry` include / 按名查找 / 数字键越界 / 手写 registerService+begin） | 7 | `catalog` + `shell::wiring` | B3 |
| `test/IIC扫描.cpp`、`test/main.cpp`、`test/README` | — | 保留，在 `test/README` 顶部加一行说明"历史遗留旧固件，不参与构建" | B0 |

**核对方式**（三条独立命令，任何一条对不上就说明表漏了文件）：

```bash
find src -type f | wc -l                                    # 30
find src -name '*.h' -print0 | xargs -0 wc -l | tail -1     # 499
find src \( -name '*.cpp' -o -name '*.c' \) ! -name main_png.c      -print0 | xargs -0 wc -l | tail -1                     # 2070
# 2070 + 499 + 7425(main_png.c) = 9994
```

`src/` 共 **30 个文件**（16 头 + 14 源）。上表不是"一行一文件"的平铺，而是按**结构变动单元**切：同一文件被拆成多行（`home_app.cpp` 拆 8+26+10+1+170 = 215 行 ✓，`tool_apps.cpp` 六个 App 段 142+91+85+141+82+76 = 617 行 + 段间空行注释 52 行 = 669 ✓）。因此**表格右侧行数直接相加会大于 9,994** —— 硬件调用子行（`ledcWriteChannel` 3 + `ledcAttachChannel` 1、`pcnt_*` 15、`Serial` 5、`setTextSink` 2 等）是所属 App 段的**子集**，只用于标出搬去哪一层，不可重复计入。逐文件核对以三条命令为准，不以表格求和为准。

---

## 16. 施工批次与验收门

### 16.1 统一验收门（每批必过）

```bash
pio run -e esp32s3                    # 固件编译通过
bash sim/sdl/build.sh                 # 仿真器编译通过
bash sim/sdl/verify.sh                # 末行 "通过 N 项"，N >= 27 且退出码 0
python tools/check_layers.py          # 已启用的规则 0 违规
```

四项全过才进下一批。任一项失败 → `git revert` 该批，不带病前进。

**基线实测（2026-11-28 在本机跑通）**：

| 项 | 实测 | 说明 |
|---|---|---|
| `bash sim/sdl/build.sh` | 退出码 0，产出 `sim/sdl/out/exlink_sim.exe` 7.6 MB | clang 22.1.0，LVGL 233 个 .o + 工程源码 + 仿真层 |
| `bash sim/sdl/verify.sh` | 退出码 0，末行 **`通过 32 项`**，FAIL 0 条 | **注意不是 36**：用 `grep -cE` 数 `pass` 与 `fail` 桩点得到 36，那是"判定站点"数（17 个 `pass` + 19 个 `fail` 分支），其中两处是 `for` 循环（`:158` 的 `for addr in 15 2F 40` 与 `:196` 的 9 个 App 布局检查），每个循环只累加计数一次。实际 PASS 明细 = 17 个静态 pass 站点 − 2 个循环站点 + 3（I2C 三地址）+ 9（9 个 App 布局）= **27**；B1 又加了 2 条数字键断言（1–8 映射、9 越界被拦）升到 **29**，B6 再加 3 条（V37 菜单映射 / V38 串口互斥 / V39 栈深钳位）到 **32** |
| `pio run -e esp32s3` | `SUCCESS`，14.86 s（缓存命中），RAM 18.4% / 60,380 B，Flash 8.5% / 1,329,430 B；产物 `.pio/build/esp32s3/firmware.bin` = **1,344,144 B** | 2026-11-28 实测。注意区分两个数：`pio` 报的 1,329,430 是 `firmware.elf` 的代码+数据段，`firmware.bin` 含引导头与校验尾部，故大 14,714 B |
| `tools/check_layers.py` | 默认 `{R4,R6}` 报 7 条；全开报 24 条 | 详见附录 A 验证矩阵 |

**所以验收门必须看"通过 N 项"这个数，不能拿 `grep -c` 的站点数当基准** —— 两者差 9，写错会让后续批次误判"少跑了 9 项"。

### 16.2 批次明细

#### B0 — 基线固化

| 动作 | 验收 |
|---|---|
| 把当前 7 个未提交文件（+226/−54）提交为一个 commit | `git status` 干净 |
| 打 tag `refactor-baseline` | `git tag -l` 出现该 tag |
| 记录 `firmware.bin` 大小 | 1,344,144 B |
| `test/README` 顶部加"历史遗留，不参与构建" | 无编译影响 |

**为什么先落 commit**：后续每批都要能 `git revert` 到明确基线。当前 7 个文件悬着，revert 会连它们一起丢。

#### B1 — 构建地基（**必须先于任何目录搬动**）

| 动作 | 验收 |
|---|---|
| `sim/sdl/build.sh:121-135` 改 `find` 自动发现 | 编译出的 `.o` 数量与改前一致 |
| 修 `sim_main.cpp:275` 的 `apps[i+1]` 越界。B1 阶段 `apps[]` 只有 9 项，循环 `i=0..8` 读 `apps[9]` 越界；把循环上界改为 `8`（`i + 1 <= 8` 即只映射 `apps[1..8]`），或等价地 `min(i + 1, kAppsCount - 1)`，`kAppsCount = sizeof(app_registry::apps)/sizeof(app_registry::apps[0])`。B3 换成 catalog 后此处整体重写 | 数字键 1–8 各自进对应 App（`sim::log_line("[sim] -> %s")` 输出与 App 名一致），数字键 9 无动作但**不崩溃、不打印乱码名** |
| 新增 `tools/check_layers.py`（附录 A 全文），先只启用 R4 + R6 | 脚本报 7 条违规（预期红灯，B3 清零） |
| `platformio.ini` 加 `extra_scripts` | `pio run` 时脚本被执行 |

#### B2 — 拆 `tool_apps.cpp`（669 行 → 6 个目录）

按 `tool_apps.cpp` 实测的 6 个匿名 namespace 边界原样切，**不重写任何逻辑**：

| 步骤 | 源行范围 | 目标 | 单独验收 |
|---|---|---|---|
| B2.1 | `:20-161` | `src/apps/pwm/pwm_app.cpp` + `.h` | verify 29 项（当批基线） |
| B2.2 | `:168-258` | `src/apps/uart/uart_app.cpp` | verify 29 项（当批基线） |
| B2.3 | `:265-349` | `src/apps/i2c/i2c_app.cpp` | verify 29 项（当批基线） |
| B2.4 | `:356-496` | `src/apps/dso/dso_app.cpp` | verify 29 项（当批基线） |
| B2.5 | `:503-584` | `src/apps/freq/freq_app.cpp` | verify 29 项（当批基线） |
| B2.6 | `:592-667` | `src/apps/wireless/wireless_app.cpp` | verify 29 项（当批基线） |
| B2.7 | `tool_apps.h` 拆 6 个 `xxx_app.h`；`home_app.cpp:20` 的 include 改为 6 条 | 删 `tool_apps.*` | verify 29 项（当批基线） |

**每步都跑一次 verify**：拆 6 个 App 时若一次拆完再验证，出问题无法定位是哪个 App 的静态变量初始化顺序变了。

#### B3 — catalog 与导航

| 动作 | 验收 |
|---|---|
| 新增 `src/app/catalog.h` / `catalog.cpp`（`AppId` + `kAppCatalog` + `kAliases` + `static_assert`） | 编译通过 |
| `home_app.cpp` 删 `kMenu`/`kTargets`/3 个 App 头 include，改 `catalog_menu_items()` | 主菜单 10 格顺序与现状逐项一致（肉眼 + `verify.sh:79` 遍历） |
| `AppManager` 签名改 `AppId`，加 `Navigator` 接口 | `sim_main.cpp` 跟着改 |
| `Home` 的 `click_cb` 改用 `ctx_->nav.push()` | R4 违规归零 |
| 删 `app_registry.h` | `grep -rn app_registry src/ sim/` 为空 |

#### B4a — PWM + 脉冲计数下沉

| 动作 | 验收 |
|---|---|
| 新增 `drivers/pwm_out.{h,cpp}`，接管 `tool_apps.cpp:71,78,87,88` | PWM 界面设置 1 kHz / 50% 时示波器读数不变 |
| 新增 `drivers/pulse_counter.{h,cpp}`，接管 `:505,542-577` | FRE Count 读数与改前一致（`verify.sh` freq 断言） |
| `domain/freq_measure.h` 接管 `×8` | host 单测 U05 通过 |

#### B4b — 电位器 + GPIO 下沉

| 动作 | 验收 |
|---|---|
| 新增 `drivers/digipot.{h,cpp}`，接管 `power_app.cpp:152-154` | 三个预设 0x10 / 0x2C / 0x56 输出不变 |
| `digipot::write()` 内部同步 `value_` | 点 5V 预设后按 `+`，写入值 = `0x2D`（修 P 级缺陷） |
| 新增 `drivers/gpio_out.{h,cpp}`，接管 `:22,160` | 电源键开关行为不变 |

#### B4c — BLE PIMPL + serial + router

| 动作 | 验收 |
|---|---|
| 新增 `drivers/ble_link.{h,cpp}`（PIMPL，`static Impl`） | `grep -rn BLEDevice src/` 只剩 `ble_link.cpp` |
| 新增 `hal/serial.{h,cpp}` + `hal/i2c_bus.{h,cpp}` | `grep -rn 'Wire\.' src/` 只剩 `i2c_bus.cpp` |
| `services/ble_uart` 重写：`SpscRing` + 状态机，删两个 `delay` | verify 的 "BLE 服务注册" 断言仍绿；手动断连后 0.5 s 内恢复广播 |
| 新增 `services/serial_router.{h,cpp}` | UART 界面与 BLE 桥互斥可观察 |
| `display.cpp` 拆出 panel/touch/keys 三个 driver | 触摸坐标、按键长按、40 行缓冲全部不变（verify 有 4 项手势断言守着） |
| `hal/input_events.h` 接管事件码宏 | `display.cpp` 不再 include `app_manager.h` |

#### B5 — domain 化 + `tick(now_ms)`

| 动作 | 验收 |
|---|---|
| `App::onLoop(uint32_t)`、`BackgroundService::tick(uint32_t)` | 9 App + 2 服务签名全改 |
| `InaData` → `domain::InaSample`；`snprintf` 移到 `domain::fmt` | 功率界面读数与改前逐位一致（3 位小数 / >10 用 2 位） |
| `domain::ina_convert` 用真实 `dt_ms` 做电荷积分 | host 单测 U03 通过；连续两次采样间隔 200 ms 时 `mAh` 增量是 100 ms 的两倍 |
| `domain/every.h` 接管两处节流 | 重试 3 s / 采样 100 ms 行为不变 |
| `app.h` 加 `set_context` | Home 覆盖，另 8 个不覆盖 |

#### B6 — 外壳瘦身 + 资源归位 + 规则全开

| 动作 | 验收 |
|---|---|
| `main.cpp` → ≤60 行 | `wc -l src/main.cpp` ≤ 60 |
| `shell/boot.cpp` 接管开机动画（含 `EXLINK_START_DSO`） | 开机动画时长、三元素滑动、2 s 闸门不变 |
| `shell/wiring.cpp` 接管服务注册，`sim_main.cpp` 复用 | 两边都不再手写注册 |
| `main_png.c` → `assets/images.c`；`ui.h` → `assets/icons.h` | 图标显示不变 |
| `ui_common` → `ui`（namespace + snake_case） | 约 30 处调用全改；`grep -rn ui_common src/` 为空 |
| `check_layers.py` 开启 R1/R2/R3/R5/R7 检查项 | 0 违规 |
| 最终体积对比 | `firmware.bin` ≤ 1,346,602 B（基线 1,344,144 + 2.4 KB 预算）；RAM 增量 ≤ 614 B |

### 16.3 批次依赖图

```
B0 ──▶ B1 ──▶ B2 ──┬──▶ B3 ──▶ B4a ──▶ B4b ──▶ B4c ──▶ B5 ──▶ B6
                   │
                   └──（B3 不是 B4 的硬前置，但 B3 先做能让 B4 的 App 改动更小）
```

B2 之后 B3/B4a 可并行（不同文件），但**同一 session 内建议串行**，避免 `build.sh` 与 `git` 状态交叉。

---

## 17. 测试策略

### 17.1 host 单测（`tests/host/`，已落地）

只编 `src/domain/**`，不链接 Arduino / LVGL / SDL。domain 层按 R2 不依赖任何平台头，
所以能直接用开发机编译器跑，比仿真器快两个数量级。

```bash
bash tests/host/run.sh          # 末行 "61 checks, 0 failures"，退出码 0
```

脚本形态（`tests/host/run.sh`，**自动发现**而不是手工枚举）：

```bash
# domain 源文件与测试用例都用 find 自动发现：加文件不必改脚本。
# build.sh 曾经手工枚举，加文件忘改就"构建通过但没编进去"。
find "$ROOT/src/domain" -type f -name '*.cpp' -print0 | sort -z
find "$HERE" -maxdepth 1 -type f -name 'test_*.cpp' -print0 | sort -z

clang++ -std=c++17 -O1 -g -Wall -Wextra     -I "$ROOT/src" -I "$HERE"     "${SRC_LIST[@]}" "${TEST_LIST[@]}" -o "$BIN"
```

三点与设计初稿不同，都是实测后定的：

- **不手工列 `src/domain/units.cpp` 等**：`units.h`、`ina_sample.h`、`freq_measure.h`、`every.h`、`menu_model.h`、`spsc_ring.h` 是 header-only，库里只有 `ina_convert.cpp` 和 `fmt.cpp` 两个 `.cpp`。
- **不开 `-Werror`**：不同 clang 版本的警告集不同，会把本地验证变成红灯噪声。当前 `-Wall -Wextra` 零警告。
- **断言不中断**：`tests/host/check.h` 的 `CHECK` 只计数并打印 `文件:行号 表达式`，一次跑完看全貌，不在第一个失败处 `exit`。

| 编号 | 用例 | 实际断言 |
|---|---|---|
| U01 | `units`: `milli_volts_to_volts(5000)` | `== 5.0f ± 1e-6` |
| U02 | `units`: `micro_amps_to_amps(-1500000)` | `== -1.5f ± 1e-6`；另测 `watts(5.0, 2.0) == 10.0f` |
| U03 | `ina_convert`: 同一 `InaRaw`，`dt=100ms` vs `dt=200ms` 的 `charge_mah` 增量 | 后者是前者 2 倍 ± 1%；`prev_ms=0` 时不加电荷；时间倒流按 `dt=0` |
| U04 | `ina_convert`: 过流钳位（原 `ina_service.cpp:74` 的 `cur > 20*1000`） | `kOverCurrentUa + 1` → `amps == 0`；边界 `== kOverCurrentUa` 仍是 20.0A |
| U05 | `freq_measure`: `pulses_to_hz(100)` | `== 800`（100 × 8） |
| U06 | `freq_measure`: `pulses_to_hz(0)`；`window_ms=0` 除零 | 都返回 `0`，不崩 |
| U07 | `fmt`: `format_volts` / `format_amps` / `format_watts` / `format_mah` | `5.000`、`12.30`、`-12.30`、`0.001`、`25.50`、mAh `0.000`/`12.346`；空指针与 `cap=0` 不崩 |
| U08 | `spsc_ring`: 写满后 `push` 返 false；跨绕回 FIFO 顺序 | 逐字节；`clear()` 后 `size()==0` |
| U09 | `menu_model`: `menu_cell_rect(0..9)` | 4 列后：`(20,4)(90,4)(160,4)(230,4)(20,82)(230,82)(90,160)`，且 `r9.y+r9.h <= 面板底边`；负索引夹到 0；`menu_row_count(10)==3 / (9)==3 / (0)==0 / (-1)==0` |
| U10 | `every`: 间隔、`reset`、uint32 回绕 | `due(0)==false`（基准初值 0，服务层在 `begin()` 做首轮动作）；`0xFFFFFFF0 → 0x00000005` 正常到期 |
| U11 | `units`: `adc_to_volts(0 / 4095 / 4096)` | `0.0f`、`3.3f`、`3.3f`（越界码值钳到满量程） |
| U12 | `units`: `duty_pct_to_raw8(0/50/100/200)` | `0`、`127`、`255`、`255`（百分比只换算一次，越界钳位） |

两条实测才发现、并已写回文档与测试的语义：

- **`menu_cell_rect(9)` 是 `(20,238)`，不是 `(20,160)`** —— 第 10 项在第 4 行，`y = 4 + 3*78 = 238`，**超出 236 高的面板**，靠面板纵向滚动可见。断言要的是"算得出屏幕外坐标"，不是"夹回可见区"。
- **`Every::due(0)` 返回 `false`** —— `last_` 初值 0，`0 - 0 < interval` 成立。这不是 bug：服务层在 `begin()` 里做首轮动作，闸门只管"后台重试节奏"。

实测：**7 个用例文件 / 68 条 check / 0 failures**。

### 17.2 仿真器新增断言（运行时 29 → 32，已完成）

新增 3 条，落进 `verify.sh` 现有分节：V37 进 `[交互链路]`，V38 进 `[交互链路]`，V39 进 `[数值]`。

| 编号 | 断言 | 方法 | 加在哪一节后 |
|---|---|---|---|
| V37 | 主菜单 10 格 ↔ `kAppCatalog` + `kMenuAliases` 映射完整 | `--dump-menu` 打印每格 `slot/label/target`，比对 `count=10` + 10 行 + 4 条关键映射（Voltmeter→DC POWER、Device→Pin Map、UART slot 3、I2C SCAN slot 4） | `:152` 顶栏检查之后 |
| V38 | 串口消费权被 BLE 桥抢占后，UART 助手不再收数据 | 同一注入跑两次对照：不抢占必须命中，加 `--steal-at 60` 必须不命中，且日志出现 `serial owner -> 2` | `:182` 串口注入断言之后 |
| V39 | 导航栈深度被钳在 `kMaxDepth` | `--push-at 20 --push-times 8` 连压 8 次，dump 里 `depth` 落在 2..4 且日志有 `pushed 8 times, depth=4` | `:237` 功率计断言之后 |

验收：`bash sim/sdl/verify.sh` 末行从 `通过 29 项` 变 `通过 32 项`，FAIL 仍为 0。**只有 `pass` 站点数一次性 +3 才算落地**；若末行数字没变，说明新断言写在了循环里或被提前 `exit` 跳过。

### 17.3 上板冒烟清单（每批后手工）

| 项 | 预期 |
|---|---|
| 开机动画 → 主菜单 | 2 s 后自动进，无黑屏 |
| 主菜单 10 格逐个进入 + 向右滑返回 | 10 次全通，无「退出又自己进来」 |
| 主菜单上横向滑动 | 不误进任何 App |
| 长按 PUSH 键 | 从子界面返回主菜单 |
| 子界面长按屏幕 | 不退出（触摸长按已隔离） |
| 功率界面：预设 5V → 按 `+` | 电位器值从 `0x2C` 递增到 `0x2D`（修 P 级缺陷后） |
| PWM 设置 1 kHz / 50% | 示波器实测频率与占空比一致 |
| FRE Count 输入 1 kHz | 读数 1000 ± 5% |
| BLE UART：手机连接 → 收发 | 双向往返，断开后 0.5 s 恢复广播 |
| DSO 波形 | 刷新流畅，无卡顿（`perf` 的 `app=` ≤ 1.2 ms） |

---

## 18. 编码规范

沿用项目现有习惯，补充本次重构的额外约定：

| 条目 | 规定 |
|---|---|
| 标准 | C++17；禁用异常与 RTTI 依赖（不主动开 `-fno-rtti`，但代码不依赖 `dynamic_cast`） |
| 命名 | 类型 `PascalCase`、函数/变量 `snake_case`（`hal` / `drivers` / `domain` / `services` / `ui`）、App 类保留现有 `PascalCase` |
| 注释语言 | 中文；**只写"为什么"，不写"是什么"**。现有三条手势修复的注释是范本 |
| `extern` | 不出现在头文件；跨 TU 共享用 `extern const` + 一个 `.cpp` 定义，或函数内静态 |
| 日志 | 单条 ≤ 100 字节；`uint64_t` 拆高低 32 位分别打印；禁用 `%f`（用 `domain::fmt` 或 `%ld` 定点） |
| 高频路径 | `onLoop` / `tick` / ISR 内不得无条件 `printf`；调试输出必须带节流（`domain::Every`） |
| 头文件 | 只 include 标准库 + 本项目头；第三方类型不出现在公开头（R7） |
| 魔数 | 布局/时序常量进 `domain` 或 `pins.h`；带单位的写进名字（`kSampleWindowMs` 而非 `kWindow`） |
| 删除死代码 | 发现既有死代码只在交付说明里提一句，不顺手删 |

---

## 19. 架构决策记录（ADR）

**ADR-01 用命名空间函数而非虚接口实现硬件抽象**
决策：PWM / PCNT / 电位器 / GPIO 用 `drivers::xxx::func()`，不给虚基类。
理由：仿真器已有链接期替身（`sim/sdl/shim/sim_ledc.cpp` 等），多实现不需要运行期多态；虚函数引入 vtable 与间接跳转，在 60 fps 路径上无收益。
若不这样选：每个 driver 要一个 `IPwmOut` 抽象基类 + 工厂 + 单例，Flash +约 1.5 KB，且仿真替身要重写成派生类。
代价：无法运行期切换实现（不需要）。

**ADR-02 BLE 用 PIMPL 且 `static Impl`（零堆）**
决策：`ble_link.h` 只暴露函数；`ble_link.cpp` 内 `struct Impl` + 函数内静态对象。
理由：泄漏的是**第三方类型**（`BLEDevice.h` 一族），不是行为，PIMPL 能一处隔离；BLE 服务全生命周期唯一一份，不需要堆分配。
若不这样选：用 `unique_ptr<Impl>` 会引入堆碎片与析构顺序问题；用接口会重新泄漏第三方类型。
代价：无法在运行期替换 BLE 实现（不需要）。

**ADR-03 注册表用编译期数组 + `static_assert`，不用运行期注册**
决策：`kAppCatalog[]` + `AppId` 枚举 + 数量断言。
理由：嵌入式没有插件加载需求；编译期表让"漏注册"从"菜单少一格、运行期才看得出"变成编译错误。
若不这样选：运行期 `register_app()` 会引入静态初始化顺序问题（现状 `app_registry.h:12-22` 已经是这个坑的雏形）。
代价：新增 App 要改枚举与表两处（但两处同文件，漏一处编译失败）。

**ADR-04 保留 LVGL 单屏模型**
决策：`push`/`pop` 继续 `lv_obj_clean(lv_scr_act())`。
理由：全部 App 坐标按单屏 320×240 绝对定位写死；换多屏/转场要重排每个 App 的布局，属重做 UI 而非重构。
若不这样选：`power_app.cpp` 的 `makeValueLabel(0xFF0000, 40, 8)` 这类硬坐标全部要改用相对布局。
代价：无法做转场动画（列 P2）。

**ADR-05 不引入 `onPause` / `onResume`**
决策：生命周期仍三方法（+ `onLoop(now)`）。
理由：`push` 已销毁旧屏，暂停语义与退出等价；引入暂停态后"恢复时重建还是复用控件"没有唯一答案。
若不这样选：每个 App 要多存一份"恢复所需状态"快照，否则恢复即重建。
代价：将来要保留滚动位置需另做状态快照（P2）。

**ADR-06 服务与 App 的 tick 带时间戳**
决策：`tick(uint32_t now_ms)` / `onLoop(uint32_t now_ms)`。
理由：节流逻辑从各服务搬到统一入参，`domain::Every` 可复用于 App；`dt_ms` 让电荷积分有正确分母（修 `ina_service.cpp:84` 的隐式假设 —— 现状 `mahAcc_ += cur` 把"每次采样"当单位，采样间隔一变读数就错）。
若不这样选：每个服务自己 `millis()`，同一帧内不同服务看到的时间不同，且无法在 host 上单测。
代价：接口变更波及 9 App + 2 服务 + `AppManager`（一次改完）。

**ADR-07 串口单一 owner + 模式路由**
决策：`hal::serial` 唯一 owner，`services::serial_router` 决定当前消费者。
理由：UART 工具与 BLE 桥接抢同一 `Serial` 是现存缺陷（`tool_apps.cpp:233` 与 `ble_uart_service.cpp:53-54`），不修则 B4 完成后缺陷被固化在 driver 之上。
若不这样选：两个消费者继续各读各的，谁先读谁吃整行。
代价：BLE 桥接与工具串口不能同时开启（物理上本来就只有一个 UART）。

---

## 20. 风险登记册

| 风险 | 触发信号 | 回退动作 |
|---|---|---|
| 拆 `tool_apps.cpp` 后静态对象初始化顺序变化 | 某 App 的 `lv_style_t` 在 `lv_init()` 前被初始化 → 花屏/断言 | 每拆一个 App 立刻 verify；出问题只 revert 该 App 的文件 |
| `name()` 字符串被改，`verify.sh` 静默少跑 | verify 输出项数从 27 降到更少（而非 fail） | 第 16.1 节把"数量不得减少"写进验收门；`grep -c` 检查 `pass` 计数 |
| `check_layers.py` 一上线全红，被注释掉 | `pio run` 每次都报 24 条违规 | 分阶段启用（7.1 表）；B1 只开 R4+R6 |
| `hal::serial` 接管 UART 后与 `Serial` 调试输出打架 | 上板看不到 `[BOOT]` 日志 | `Serial.begin(115200)` 保留在 `main.cpp` 开头，`hal::serial::begin()` 只改波特率不改引脚 |
| BLE PIMPL 的 `static Impl` 析构顺序 | 关机时崩溃（`BLEDevice::deinit` 在 `Impl` 析构后调） | `Impl` 不放析构逻辑，显式 `init`/`deinit` 由 `shell::wiring` 控制 |
| `App* stack_[4]` 上限被突破 | dump 里 `depth=5` | `push()` 校验上限 + 日志；`kMaxDepth = 4` 只在 `app_manager.cpp` 一处定义 |
| host 单测因浮点精度失败 | U03 差 1% 边界 | 断言用相对误差而非绝对相等；`-O1` 而非 `-O2` 编单测 |
| 仿真器 `find` 自动发现把 `main_png.c` 编成 C++ | 编译报错 `lv_img_dsc_t` 未定义 | `compile_one` 已按后缀分派 `CC`/`CXX`（`build.sh:92-105`），保持该逻辑 |
| `ui_common` → `ui` 改名漏改 | 链接错误 `undefined reference to ui_common::pinBadge` | 改名后 `grep -rn ui_common src/ sim/` 必须为空 |
| 迁移映射表遗漏文件 | 某文件既不在旧位置也不在新位置 | 第 15 节行数合计 9,994 与 `wc -l` 对账 |

---

## 附录 A：`tools/check_layers.py` 全文

脚本已落地为仓库内的 `tools/check_layers.py`，并由 `platformio.ini` 的
`extra_scripts = pre:tools/check_layers.py` 挂在每次 `pio run` 之前。下面是**仓库里那份的实跑版本**
（与本文档早期草案的差异见 A.3）。

### A.1 实跑结果

| 输入 | 启用规则 | 结果 |
|---|---|---|
| 重构前仓库（30 文件 / 77 处跨模块 include） | `{R4, R6}` | **7 条**：`home_app.cpp:17,196`、`power_app.cpp:5,6`、`tool_apps.cpp:6,7`、`display.cpp:7` |
| 重构前仓库 | 全规则 | **24 条**：上述 6 处 `../` + `home_app.cpp:196` + 17 处 BLE 类型 |
| 重构后仓库（82 文件 / 198 处 include） | 全规则 | **0 条** ✅ |
| 合成的目标态目录树（39 文件 / 83 处 include） | 全规则 | **0 条** |
| 目标态树 + 5 个故意植入的违规（R1/R3/R4/R5/R6 各一） | 全规则 | **5 条，逐条命中**，规则名正确 |
| 目标态树 + `domain/units.h` 里加 `#include <Arduino.h>` | 全规则 | **1 条 R2** |

第 3 行是 B6 的验收证据：目录搬完、规则开满，真实代码零违规。第 4–6 行是关键的自证——目标态不误报
说明白名单表（`LAYERS` / `LVGL_ALLOW` / `BLE_ALLOW` / `NAV_ALLOW` / `PLATFORM_RE`）本身正确；负例逐条命中
说明规则真的在检查，不是空转。

### A.2 脚本全文

```python
#!/usr/bin/env python3
"""分层依赖检查：把架构规则变成可执行的构建门。

用法：
    python tools/check_layers.py       # 全量检查，有违规则退出码 1
    python tools/check_layers.py -v    # 逐条打印判定过程

规则模型：源文件所在模块目录 -> 允许 include 的项目内路径前缀白名单。
白名单之外的一律违规（不用黑名单，避免漏项）。
第三方头（Arduino.h / lvgl.h / Wire.h ...）不参与前缀匹配，
由 R3 / R5 两条专项规则单独约束。

include 解析：工程统一用 `-I src`（见 sim/sdl/build.sh 的 INCS），
所以 `#include "hal/display.h"` 一律按 src 根相对解析；只有指向本文件
同目录的裸文件名（"home_app.h"）才按文件相对解析。`"../"` 形式直接判 R6。

目录搬迁（B2/B3）完成后，src/app/apps/ 与 src/app/services/ 两个过渡键
已经删除：留着它们会让"文件搬回旧目录"这种回退静默通过检查。
"""
import re
import sys
from pathlib import Path

# Windows 默认用 cp936 写 stdout，PIO/Git Bash 按 UTF-8 解码会变乱码。
# 统一成 UTF-8，两边都能读。
for _s in (sys.stdout, sys.stderr):
    try:
        _s.reconfigure(encoding="utf-8", errors="replace")
    except (AttributeError, ValueError):
        pass

# PIO 用 exec 执行 extra_scripts，没有 __file__；此时 cwd 是项目根，
# 退化为相对路径解析，结果一致。PIO 分支里还会用 $PROJECT_DIR 校正一次。
_HERE = Path(globals().get("__file__", "tools/check_layers.py")).resolve()
ROOT = _HERE.parent.parent
SRC = ROOT / "src"

INCLUDE_RE = re.compile(r'^\s*#\s*include\s+([<"])([^>"]+)[>"]', re.M)

PROJECT_PREFIXES = ("app/", "apps/", "domain/", "services/", "drivers/",
                    "hal/", "ui/", "assets/", "shell/")

_APP_DEPS = ("app/", "domain/", "services/", "drivers/", "hal/", "ui/", "assets/")
_SVC_DEPS = ("app/", "domain/", "drivers/", "hal/")

LAYERS = {
    # ---- 目标布局 ----
    "apps/":         _APP_DEPS,
    "services/":     _SVC_DEPS,
    "drivers/":      ("domain/", "hal/"),
    "hal/":          ("domain/",),
    "domain/":       (),
    "ui/":           ("domain/", "hal/", "assets/"),
    "assets/":       (),
    # 框架层（app.h / app_manager / app_registry / catalog）是组合根的邻居，
    # 允许看到 apps/（注册表天然要知道所有 App）
    "app/":          ("app/", "apps/", "domain/", "hal/", "ui/", "assets/"),
    "shell/":        ("*",),
}

# hal/ 的反向依赖例外：hal/display.cpp 不是硬件抽象，而是 **LVGL 绑定层**
# ——它回答"LVGL 要什么回调、回调怎么翻译成驱动调用"，天然在 drivers 之上。
# 让它 include 面板/触摸/按键驱动是设计意图（见设计文档 6.13），
# 但它仍然不许碰 LVGL 之外的上一层（services / apps）。
HAL_UPWARD_ALLOW = {"hal/display.cpp": ("drivers/",)}

# R3 例外：渲染与输入驱动自身实现必须碰 lvgl
LVGL_ALLOW = ("hal/display.h", "hal/display.cpp", "hal/input_events.h",
              "drivers/panel_st7789.cpp", "drivers/touch_cst816t.cpp")
LVGL_RE = re.compile(r'^\s*#\s*include\s*<(lvgl\.h|TFT_eSPI\.h|CST816T\.h)>', re.M)

# R2：domain 是纯计算层，平台头一个都不许进。
# 这些头不落在 PROJECT_PREFIXES 里，LAYERS 白名单抓不到，必须单列。
PLATFORM_RE = re.compile(
    r'^\s*#\s*include\s*[<"]'
    r'(Arduino\.h|Wire\.h|HardwareSerial\.h|Print\.h|SPI\.h|'
    r'lvgl\.h|TFT_eSPI\.h|CST816T\.h|'
    r'esp_[a-z0-9_]+\.h|driver/[a-z0-9_]+\.h)'
    r'[>"]', re.M)

# R5：BLE 第三方类型只允许出现在 PIMPL 实现里
BLE_SYMBOL = re.compile(r'\b(BLEDevice|BLEServer|BLECharacteristic|BLE2902)\b')
BLE_ALLOW = "drivers/ble_link.cpp"

# R4：导航单例只允许在组合根
NAV_CALL = "AppManager::instance"
NAV_ALLOW = ("shell/", "app/app_manager.", "main.cpp")

# 全部规则已清零（B6 验收），新增违规立即失败。
ENABLED = {"R1", "R2", "R3", "R4", "R5", "R6"}


def module_of(rel):
    """返回 (层前缀, 模块目录)。

    层前缀用于查白名单；模块目录用于判断"是否在自身模块内"。
    apps 的模块目录取到 App 名一层（apps/home/），其余与层前缀一致。
    """
    best = None
    for prefix in LAYERS:
        if rel.startswith(prefix) and (best is None or len(prefix) > len(best)):
            best = prefix
    if best is None:
        return None, None
    if best.startswith("apps/"):
        return best, "/".join(rel.split("/")[:2]) + "/"
    return best, best


def resolve(rel, inc):
    """返回 include 目标在 src 下的路径；无法归入工程时返回 None。"""
    if inc.startswith(PROJECT_PREFIXES):
        return inc                                  # -I src 根相对
    same_dir = (Path(rel).parent / inc).as_posix()
    if same_dir.startswith(PROJECT_PREFIXES):
        return same_dir                             # 同目录裸文件名
    return None


def main():
    verbose = "-v" in sys.argv
    if not SRC.is_dir():
        print(f"[check_layers] src dir not found: {SRC}", file=sys.stderr)
        return 2

    files = sorted(p for p in SRC.rglob("*")
                   if p.suffix in (".c", ".cpp", ".h", ".hpp"))
    violations = []
    checked = 0

    for path in files:
        rel = path.relative_to(SRC).as_posix()
        text = path.read_text(encoding="utf-8", errors="replace")
        layer, module = module_of(rel)
        allowed = LAYERS.get(layer, ()) if layer else ()
        allowed = tuple(allowed) + HAL_UPWARD_ALLOW.get(rel, ())

        for m in INCLUDE_RE.finditer(text):
            inc = m.group(2)
            lineno = text[:m.start()].count("\n") + 1

            if "R6" in ENABLED and inc.startswith("../"):
                violations.append(f"{rel}:{lineno}: R6 relative include not allowed: \"{inc}\"")
                continue

            if layer is None:
                continue
            target = resolve(rel, inc)
            if target is None:
                continue  # 标准库 / 第三方，交给 R3 / R5

            checked += 1

            # R1：App 之间禁止互相 include（只在自己目录内合法）。
            # 先判 R1 再判白名单，否则会被通用白名单消息盖掉，报错读不出规则名。
            if layer.startswith("apps/") and target.startswith("apps/") \
                    and not target.startswith(module):
                violations.append(
                    f"{rel}:{lineno}: R1 app must not include another app: {target}")
                continue

            ok = allowed == ("*",) or target.startswith(module) \
                or any(target.startswith(a) for a in allowed)

            if verbose:
                print(f"  {'ok ' if ok else 'NG '} {rel}:{lineno} -> {target}")
            if not ok:
                violations.append(
                    f"{rel}:{lineno}: {module or '?'} must not include {target}"
                    f" (allowed: {', '.join(allowed) or 'own module only'})")

        if "R2" in ENABLED and rel.startswith("domain/"):
            for m in PLATFORM_RE.finditer(text):
                lineno = text[:m.start()].count("\n") + 1
                violations.append(
                    f"{rel}:{lineno}: R2 domain must not include platform header <{m.group(1)}>")

        if "R3" in ENABLED and rel.startswith(("hal/", "drivers/")) \
                and rel not in LVGL_ALLOW:
            for m in LVGL_RE.finditer(text):
                lineno = text[:m.start()].count("\n") + 1
                violations.append(f"{rel}:{lineno}: R3 non-render layer must not include <{m.group(1)}>")

        if "R4" in ENABLED and not rel.startswith(NAV_ALLOW):
            for i, ln in enumerate(text.splitlines(), 1):
                if NAV_CALL in ln and not ln.lstrip().startswith(("*", "//")):
                    violations.append(f"{rel}:{i}: R4 {NAV_CALL} used outside composition root")

        if "R5" in ENABLED and rel != BLE_ALLOW:
            for i, ln in enumerate(text.splitlines(), 1):
                if BLE_SYMBOL.search(ln) and not ln.lstrip().startswith(("*", "//")):
                    violations.append(
                        f"{rel}:{i}: R5 BLE type used outside {BLE_ALLOW}")

    print(f"[check_layers] scanned {len(files)} files, {checked} cross-module includes; "
          f"rules enabled: {sorted(ENABLED)}")
    if violations:
        print(f"[check_layers] {len(violations)} violation(s):")
        for v in violations:
            print("  " + v)
        return 1
    print("[check_layers] 0 violations")
    return 0


if __name__ == "__main__":
    sys.exit(main())


# ---- PlatformIO 集成 ----------------------------------------------------
# `extra_scripts = pre:tools/check_layers.py` 时，SCons 每次 `pio run` 都会
# 执行本文件一次。检查放在加载期而不是 AddPreAction("buildprog")：
# 后者只在 firmware.elf 需要重新链接时才触发，改了源码但没动 elf 就漏检，
# 而分层的违规恰恰可能只是 include 变化、不影响产物哈希。
try:
    Import("env")           # noqa: F821  —— 仅 PIO 环境下存在

    # 以 SCons 给出的项目根为准，避免依赖 cwd 或 __file__
    ROOT = Path(env.subst("$PROJECT_DIR")).resolve()   # noqa: F821
    SRC = ROOT / "src"

    _rc = main()
    if _rc != 0:
        # SCons 不认 env.Exit；抛异常才是让构建失败的正规做法。
        # 现在没有已知违规，任何一条都意味着新代码破坏了分层，必须拦住。
        raise SystemExit(f"[check_layers] layer rules violated, rc={_rc}")
except NameError:
    pass                    # 独立 CLI 模式（python tools/check_layers.py）

```

### A.3 与早期草案的差异（施工中实际踩出来的）

| 改动 | 原因 |
|---|---|
| 删掉 `LAYERS` 里的 `app/apps/`、`app/services/` 过渡键，`ENABLED` 开满 | 目录搬完后留着过渡键，会让"文件搬回旧目录"这种回退静默通过 |
| 新增 `HAL_UPWARD_ALLOW = {"hal/display.cpp": ("drivers/",)}` | `hal/display.cpp` 不是硬件抽象而是 **LVGL 绑定层**，它 include 面板/触摸/按键驱动是设计意图；用**具名例外**而不是放宽 `hal/` 整层 |
| 诊断消息与 docstring 全改 ASCII 英文 | Windows python 默认 cp936 写 stdout，PIO/Git Bash 按 UTF-8 解码会乱码；再加 `sys.stdout.reconfigure(encoding="utf-8")` |
| `_HERE = Path(globals().get("__file__", "tools/check_layers.py")).resolve()` | SCons 用 `exec` 执行 `extra_scripts`，**没有 `__file__`**，直接用会 `NameError` |
| 改在**脚本加载期直接执行** `main()`，不用 `env.AddPreAction("buildprog", ...)` | pre-action 只在 firmware.elf 需要重链接时才触发；只改 include（正是 R6 要抓的）而产物哈希不变时会漏检 |
| 违规时 `raise SystemExit(...)` | SCons 不认 `env.Exit` |

### A.4 PIO 集成

```python
try:
    Import("env")           # noqa: F821  —— 仅 PIO 环境下存在
    _ROOT = Path(env.subst("$PROJECT_DIR")).resolve()   # noqa: F821
    ...
    _rc = main()
    if _rc != 0:
        # SCons 不认 env.Exit；抛异常才是让构建失败的正规做法
        raise SystemExit(f"[check_layers] layer rules violated, rc={_rc}")
except NameError:
    pass                    # 独立 CLI 模式（python tools/check_layers.py）
```

---

## 附录 B：批次 checklist（施工后回填）

`[x]` = 已完成并验收；`[ ]` = 未做（含原因）。

### B0 — 基线
- [x] `test/README` 加"历史遗留，不参与构建"说明
- [x] 记录基线 `firmware.bin` = 1,344,144 B（作为体积对比基准）
- [ ] 把 B0 之前的 7 个未提交文件单独提交为一个 baseline commit
- [ ] `git tag refactor-baseline`

> 后两项没做：本次施工按"不代为提交"的约定，全部改动留在工作区，由你决定如何切 commit。
> 代价是 `git revert` 不能按批粒度回退 —— 需要回退时按 `git status` 的路径清单手工挑。

### B1 — 构建地基
- [x] `build.sh` 改 `find` 自动发现（含 `.c`，排除 `SIM_REPLACED` 三个替身）
- [x] 非 LVGL 目标文件集合与改前逐字节一致（22 个：11 工程 + 1 第三方 + 10 shim）
- [x] `sim_main.cpp` 数字键越界修复（`enter_app_by_digit` + `kAppCatalogCount` 上界）
- [x] `tools/check_layers.py` 落地，`platformio.ini` 挂 `extra_scripts`
- [x] `pio run` + `build.sh` + `verify.sh` 全绿

### B2 — 拆 `tool_apps.cpp`
- [x] B2.1 `PwmApp` → `apps/pwm/pwm_app.cpp`（159 行）
- [x] B2.2 `UartApp` → `apps/uart/uart_app.cpp`（106 行）
- [x] B2.3 `I2cApp` → `apps/i2c/i2c_app.cpp`（101 行）
- [x] B2.4 `DsoApp` → `apps/dso/dso_app.cpp`（159 行）
- [x] B2.5 `FreqApp` → `apps/freq/freq_app.cpp`（100 行）
- [x] B2.6 `WirelessApp` → `apps/wireless/wireless_app.cpp`（93 行）
- [x] B2.7 删 `tool_apps.*`

### B3 — catalog 与导航
- [x] `src/app/catalog.h` / `catalog.cpp` 落地，`static_assert` 生效
- [x] `kAliases` 覆盖 Voltmeter / Device（10 个菜单入口 = 8 项主表 + 2 个别名）
- [x] Home 删双表 + 8 条 App 头 include，改 `catalog_menu_items()`
- [x] `AppManager : Navigator`，`start/push/pop` 签名改 `AppId`
- [x] `sim_main.cpp` 跟改（`goto_app` 用 `catalog_find_by_name`）
- [x] 删 `app_registry.h`、删 `src/app/apps/` 目录
- [x] R4 违规 = 0

### B4a / B4b / B4c
- [x] `drivers/pwm_out`、`drivers/pulse_counter`
- [x] `drivers/digipot`（`g_value` 只在 `endTransmission()==0` 后更新）、`drivers/gpio_out`
- [x] `drivers/ble_link`（PIMPL）、`hal/serial`、`hal/i2c_bus`
- [x] `services/serial_router`
- [x] `display.cpp` 拆 panel/touch/keys
- [x] `hal/input_events.h` 接管事件码
- [x] `grep -rn BLEDevice src/` 只剩 `drivers/ble_link.cpp`
- [x] `grep -rn 'Wire\.' src/` 只剩 `hal/i2c_bus.cpp`、`drivers/digipot.cpp`、`drivers/i2c_scanner.cpp`（后两者是器件协议）

### B5 — domain 化 + `tick(now_ms)`
- [x] `App::onLoop(uint32_t)`、`BackgroundService::tick(uint32_t)` 全改
- [x] `InaData` → `domain::InaSample`
- [x] `domain::fmt` 接管格式化（禁 `%f` 之外的浮点扩展）
- [x] 电荷积分用真实 `dt_ms`
- [x] `domain::Every` 接管三处节流（探测 3 s / 采样 100 ms / 图表 100 ms）
- [x] `tests/host` U01–U12 全绿（68 checks / 0 failures）

### B6 — 外壳瘦身 + 资源归位 + 规则全开
- [x] `main.cpp` 60 行
- [x] `shell/boot.cpp`、`shell/wiring.cpp`
- [x] `assets/images.c`、`assets/icons.h`
- [x] `ui_common` → `ui`（namespace + snake_case），全仓库零残留
- [x] `ENABLED` 全开，0 违规
- [x] `verify.sh` **32 项**全绿（29 → 32 的三条新断言 V37/V38/V39 已落地）
- [x] `firmware.bin` **1,339,968 B** ≤ 1,346,602 B；RAM 60,972 B（比基线 +592 B，在 ≤614 B 预算内）
- [ ] 上板冒烟 10 项（需真机）

### B7 — 返工（施工后自审补齐，2026-11-28）
- [x] `domain::freq_measure` 接线（freq_app 不再自己 `*8`）
- [x] `domain::menu_model` 接线（home_app 删本地布局常量）
- [x] `domain::adc_to_volts` 接线 + `[0,3.3]` 钳位（dso_app）
- [x] `domain::duty_pct_to_raw8` 新增并接管换算；修 PWM 占空比双重换算回归（50% 曾饱和到 100%）
- [x] `pwm_out::start/set_duty` 频点与占空比越界校验，越界不落外设
- [x] U11/U12 两条 host 断言钉住上述两处纯换算

### B8 — 主菜单流畅度（2026-11-28，详见 §12.2）
- [x] `menu_model` 改 4 列 66×76、列距 70 → 10 项压进 3 行，一屏铺满
- [x] 面板 `lv_obj_clear_flag(..., LV_OBJ_FLAG_SCROLLABLE)`；标签降 10px 防折行
- [x] `app_manager` 增 `PRESSED`/`PRESSING`：纵向拖动 > 12 px 吞掉触摸，不再误判为点击
- [x] `freq_app` 用实测窗口换算（原固定 125 ms 在 128 ms 步进下偏高 2~5%）
- [x] 仿真 `sim_flushed_px()` + `[perf] flushed_px=` + `verify.sh` 两项断言（拖动无整块重绘、不误触）
- [x] `pio run -e esp32s3 -t upload --upload-port COM4` 烧录通过（653.43 kB，hash verified）
- [ ] 上板手感确认：4 列菜单拖动/进出是否顺滑（需真机，待用户确认）

---

## 附录 C：终态目录树

```
src/
├── main.cpp                    ≤ 60 行
├── app/
│   ├── app.h                   App / BackgroundService（onLoop/tick 带 now_ms）
│   ├── app_context.h           AppContext（nav 函数指针 + self）
│   ├── app_manager.h / .cpp    AppManager : Navigator（含三条手势修复）
│   ├── catalog.h / .cpp        AppId + kAppCatalog + kAliases + catalog_menu_items()
│   └── nav.h                   Navigator 接口（外壳与 App 的唯一导航通道）
├── apps/
│   ├── home/                   home_app.{h,cpp}
│   ├── pinmap/                 pinmap_app.{h,cpp}
│   ├── power/                  power_app.{h,cpp}
│   ├── pwm/                    pwm_app.{h,cpp}
│   ├── uart/                   uart_app.{h,cpp}
│   ├── i2c/                    i2c_app.{h,cpp}
│   ├── dso/                    dso_app.{h,cpp}
│   ├── freq/                   freq_app.{h,cpp}
│   └── wireless/               wireless_app.{h,cpp}
├── domain/                     units / ina_sample / ina_convert / freq_measure /
│                               fmt / menu_model / spsc_ring / every
├── services/                   ina / ble_uart / serial_router
├── drivers/                    pwm_out / pulse_counter / digipot / gpio_out /
│                               ble_link / panel_st7789 / touch_cst816t / keys /
│                               i2c_scanner（第二路 I2C，板侧排针）
├── hal/                        i2c_bus / serial / adc_stream / display /
│                               buzzer / perf / pins / input_events
├── ui/                         ui.h / ui.cpp（namespace ui，snake_case）
├── assets/                     images.c（原 main_png.c）/ icons.h（原 ui.h）
└── shell/                      boot.h/.cpp、wiring.h/.cpp

tools/check_layers.py
tests/host/run.sh + test_*.cpp
sim/sdl/                       不变，但 build.sh 改 find 自动发现
```

---

**文档结束**。施工从 B0 开始；每批的验收门见 16.1，回退策略见 20。
