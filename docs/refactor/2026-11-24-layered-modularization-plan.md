# Exlink 固件分层解耦重构方案（第二轮）

日期：2026-11-24
状态：提案（未落地，需操作者确认决策点 D1–D5）
基线：commit `bab41b4`（App 框架重构 + SDL 仿真器 + 帧率优化）
上一轮方案：`docs/superpowers/specs/2026-11-22-exlink-app-framework-design.md`

---

## 0. 一句话结论

第一轮已经建立了「App 生命周期 + 服务 + HAL」的骨架，但**边界只画到了文件级，没画到依赖级**：主菜单反向依赖 7 个具体 App、6 个 App 挤在 `tool_apps.cpp` 一个编译单元里、App 层直接操作 LEDC/PCNT/I2C 寄存器、服务实现把 BLE 栈类型泄漏进公开头、注册表在头文件里定义数组。本轮把「谁可以依赖谁」变成可机械检查的规则，并给出 6 批可独立编译、可回滚的施工顺序。

**本轮不改变任何行为**：不改布局坐标、不改交互手势、不改数值精度（唯一的例外是 R5 需要重新对齐 SRT 格式化，见该节验收口径）。

---

## 1. 现状证据（问题都带位置）

| # | 问题 | 证据位置 | 影响 |
|---|------|----------|------|
| P1 | 注册表在头文件里定义数组，非 `inline`/`static` | `src/app/app_registry.h:12-22` | ODR 隐患；目前仅 `src/main.cpp:11` 与 `sim/sdl/sim_main.cpp:30` 各包含一次，任一新 TU 包含即多重定义 |
| P2 | 菜单表与注册表是两份真相源 | `src/app/apps/home_app.cpp:25-49`（`kMenu[]` 10 项 + `kTargets[]` 10 项 + `static_assert` 只校验长度） | 新增 App 要改 registry + kMenu + kTargets 三处，与上一轮 spec「注册表加一行」的目标不符；`power_app()` 占 2 槽、`pinmap_app()` 占 2 槽靠数组位置约定 |
| P3 | 主菜单反向依赖所有 App | `src/app/apps/home_app.cpp:16-20` include `pinmap_app.h`/`power_app.h`/`tool_apps.h` | 依赖方向应为 home → catalog → apps，现在是 home → 7 个具体 App，删改任一 App 都动 home |
| P4 | 6 个 App 挤在一个 669 行 TU | `src/app/apps/tool_apps.cpp`：`PwmApp` 22-159、`UartApp` 170-256、`I2cApp` 267-347、`DsoApp` 375-494、`FreqApp` 508-582、`WirelessApp` 594-665 | 无法按 App review/diff；一个 App 的 static 状态污染整文件符号表 |
| P5 | App 层直摸硬件 | `ledcAttachChannel/ledcWriteChannel` `tool_apps.cpp:71,78,87,88`；`pcnt_*` 与 `PCNT_UNIT_0` `tool_apps.cpp:505,542-577`；`Wire.beginTransmission(0x2F)` `power_app.cpp:152-154`；`digitalWrite(LED_PIN)` `power_app.cpp:23` | 全工程 apps 层共 24 处直接硬件 API；换屏/换板/上仿真都要在业务代码里动刀 |
| P6 | 服务实现类型泄漏到公开头 | `src/app/services/ble_uart_service.h:3-6` include `<BLEDevice.h>` 等，类继承 `BLEServerCallbacks`/`BLECharacteristicCallbacks` | 任何包含该头的 App 都被迫编 BLE 栈；`sim/sdl/shim/` 需维护 6 个 BLE 假头才能编过 |
| P7 | 回调用裸函数指针，单接收者 + 手动防悬空 | `ble_uart_service.h:25-26` `using TextSink = void(*)(const char*)`；`tool_apps.cpp:637,641` set/clear | 无上下文指针；App 退出必须显式 `setTextSink(nullptr)`，漏写即悬空调用 |
| P8 | 数据在服务层就被格式化成字符串 | `ina_service.h:17-23` `char voltage[12]` 等 4 个缓冲 + `bool valid` | 精度/单位变化要改服务；无法单测换算；RAM 多占 52B 且不可复用 |
| P9 | 调度器无时间参数，节流样板重复 | `app.h:23-28` `tick()`；`ina_service.h:42-48` `lastProbeMs_`/`lastSampleMs_`/`kSampleIntervalMs` | 每个服务重复 4 行节流代码；无法在 host 上测"到点才采样" |
| P10 | App 直连导航单例 | `home_app.cpp:196`、`power_app` 等同模式 `AppManager::instance().push(...)` | App 不能脱离 LVGL 屏幕栈单测；导航策略（手势/长按）与屏幕管理混在 `app_manager.cpp:13-111` |
| P11 | 入口混入业务视图 | `src/main.cpp:24-104` 开机动画 2000ms 闸门 + 3 条动画；`:96-101` 直接引用 `home_app()`/`dso_app()` | main.cpp 166 行，其中 80 行是 boot 视图；入口不该知道具体 App |
| P12 | 资源与代码同目录；构建脚本手工枚举源文件 | `src/main_png.c`（7425 行）、`src/ui.h`（仅 3 处 include：`main.cpp:14`、`home_app.cpp:23`、`tool_apps.cpp:12`）；`sim/sdl/build.sh:122-137` `SRC_LIST` 硬编码 11 个文件 | 本轮要拆目录，漏改 build.sh 就是链接错误 —— 这是施工期最大的隐性风险 |
| P13 | 测试目录是历史遗留 | `test/main.cpp`（4127B，旧单文件固件）、`test/IIC扫描.cpp`；无 host 单测 | `pio test` 会误跑旧固件；domain 逻辑零覆盖，全靠 `sim/sdl/verify.sh` 端到端 |

---

## 2. 目标架构

### 2.1 分层与依赖方向（只允许向下，同层只走接口）

```
L4 shell        src/main.cpp · shell/boot_app.*           组合根：唯一知道全部具体实现
                 ↓
L3 features     src/apps/<app>/                            每个 App 一个目录；禁止互相 include
                 ↓ 只依赖 domain/api 与 ui
L2 domain       src/domain/（纯 C++，无 Arduino/LVGL）     测量换算、格式化、菜单模型
   services     src/services/（有状态后台：ina、ble_uart）  通过 drivers 访问硬件
                 ↓
L1 drivers      src/drivers/                               芯片级适配：pwm·pulse·digipot·ble_link·panel
                 ↓
L0 platform     src/hal/（pins、millis、i2c bus、gpio）+ src/assets/
support         src/ui/（LVGL 公共件）· sim/（替身）· tests/（host 单测）
```

### 2.2 五条硬规则（可 grep 检查，写进 CI 脚本）

1. `src/apps/**` 不得 include `src/apps/**`（App 之间零耦合）；跳转只允许 `nav.push(AppId::X)`。
2. `src/domain/**` 不得 include `Arduino.h`、`lvgl.h`、`Wire.h`、任何 `driver/*`。
3. `src/hal/**`、`src/drivers/**` 不得 include `lvgl.h`（例外：`drivers/panel_*` 自己的 flush 实现）。
4. `AppManager::instance()` 只允许出现在 `src/main.cpp`、`src/shell/**`、`src/app_manager.cpp`。
5. 任何 `#include <BLEDevice.h>` 只允许出现在 `src/drivers/ble_link.cpp`。

### 2.3 目标目录

```
src/
├── main.cpp                     # ≤60 行：hal init → services.begin → nav.start
├── shell/
│   └── boot_app.{h,cpp}         # 原 main.cpp:24-104 的开机动画（AppId::Boot）
├── app_manager.{h,cpp}          # 只保留：栈 + 屏幕切换 + 输入手势绑定（策略不变）
├── app.h                        # App / BackgroundService / AppContext / LaplaceArg
├── catalog.{h,cpp}              # 唯一真相源：AppEntry 表 + AppId 枚举 + 一致性 static_assert
├── domain/
│   ├── ina_sample.h             # InaSample{float volt,amp,watt,mAh; bool valid}
│   ├── freq_measure.h/.cpp      # 原 kSampleHz/kFreqIntervalMs ×8 量化公式
│   └── fmt.h/.cpp               # 数值 → "5.000" 之类的字符串（UI 专用格式化）
├── services/
│   ├── ina_service.{h,cpp}
│   └── ble_uart_service.{h,cpp} # 公开头只剩 class + unique_ptr<Impl>（PIMPL）
├── drivers/
│   ├── pwm_out.{h,cpp}          # ledcAttachChannel/ledcWriteChannel
│   ├── pulse_counter.{h,cpp}    # pcnt_* 配置与读数
│   ├── digipot.{h,cpp}          # MCP4017 @0x2F
│   ├── gpio_out.{h,cpp}         # digitalWrite 抽象
│   └── ble_link.{h,cpp}         # 唯一 include BLE 栈的 TU
├── hal/                         # display / buzzer / adc_stream / perf / pins（保留）
├── ui/
│   └── ui_common.{h,cpp}        # 保留
├── assets/
│   ├── images.c                 # 原 src/main_png.c
│   └── images.h                 # 原 src/ui.h（改名，避免与 LVGL ui 混淆）
└── apps/
    ├── home/home_app.{h,cpp}
    ├── pinmap/pinmap_app.{h,cpp}
    ├── power/power_app.{h,cpp}
    ├── pwm/pwm_app.cpp
    ├── uart/uart_app.cpp
    ├── i2c_scan/i2c_app.cpp
    ├── dso/{dso_app.cpp,dso_view.cpp}      # 仅这三个拆 view/ctrl
    ├── freq/{freq_app.cpp,freq_measure_view.cpp}
    └── wireless/wireless_app.cpp
```

### 2.4 view/ctrl 拆与不拆（明确取舍，避免过度设计）

- **拆**：`dso`、`freq`、`power` —— 有持续采样状态 + 图表 + 数值格式化，逻辑可脱离 LVGL 测。
- **不拆**：`pinmap`、`i2c_scan`、`uart`、`pwm`、`wireless` —— 界面即逻辑，拆了只多一层转发。判断标准：**如果 view 层能写出不含 `lv_` 的有意义函数，才拆。**

---

## 3. 关键接口设计（骨架，非最终代码）

### 3.1 注册表：单一真相源 + 编译期一致性

```cpp
// src/catalog.h
enum class AppId : uint8_t { Boot, Home, PinMap, DcPower, Voltmeter, Pwm,
                             Uart, I2cScan, Dso, Freq, Wireless, DeviceInfo, COUNT };

struct AppEntry {
    AppId                id;
    const char*          label;   // 菜单文字
    const lv_img_dsc_t*  icon;    // 菜单图标
    App&               (*factory)();
};

extern const AppEntry kAppCatalog[];
constexpr size_t kAppCatalogSize = (size_t)AppId::COUNT;
```

```cpp
// src/catalog.cpp —— 唯一的表，home 不再 include 任何具体 App
const AppEntry kAppCatalog[] = {
    { AppId::PinMap,   "Pin Map",    &pinmap_png,    &pinmap_app   },
    { AppId::DcPower,  "DC POWER",   &power_png,     &power_app    },
    { AppId::Pwm,      "PWM OUT",    &pwm_png,       &pwm_app      },
    ...
};
static_assert(std::size(kAppCatalog) == kAppCatalogSize, "catalog/app 数量不一致");
```

- **P2 解决**：菜单只遍历 `kAppCatalog`（跳过 `AppId::Home`/`Boot`），点击 → `nav.push(entry.id)`。`static_assert` 从「长度=10」升级为「数量与 AppId 枚举一致」，加 App 少写一行直接编译失败。
- **P1 解决**：表定义进 `.cpp`，头文件只留 `extern` 声明 + 枚举。
- **D1 决策点**：`Voltmeter` 现在复用 `power_app()` 实例（`home_app.cpp:47`），`DeviceInfo` 复用 `pinmap_app()`。两种做法：
  - (a) 保持复用：catalog 里两项指向同一 factory，`label`/`icon` 不同 → 行为零变化，但 `App::name()` 仍返回 "DC POWER"，菜单标题不匹配；
  - (b) 给 `App` 加 `onEnter(const LaunchArg&)`，`LaunchArg{mode}`，`PowerApp` 按 mode 切电压/功率布局 → 语义清晰，但要动 power_app 的布局分支。
  - **建议 (a) 本轮先做**（纯结构重构），(b) 列为 P2 功能项。

### 3.2 导航器：App 不再认识 AppManager

```cpp
// src/app.h
class Navigator {
public:
    virtual void push(AppId) = 0;
    virtual void pop() = 0;
    virtual void replace(AppId) = 0;
    virtual bool atRoot() const = 0;
    virtual ~Navigator() = default;
};

struct AppContext {
    Navigator& nav;
    // 服务访问入口（本轮只放已存在的服务，不预埋「未来可能用到」的字段）
};
```

`AppManager : public Navigator`，`push/pop/replace` 内部做原来的 `onExit → lv_obj_clean → onEnter → enableSwipeBack`（`app_manager.cpp:24-111` 逻辑不变）。App 构造函数注入 `AppContext&` 或用 `App::bind(AppContext&)` 一次性注入，App 内调 `ctx_.nav.push(AppId::Dso)`。

- **P10 解决**：App 可传入假 Navigator 单测；`AppManager::instance()` 从 App 层消失。
- 施工注意：现在 App 是函数内 static 单例（`home_app.cpp:213` 等），注入要幂等（`bind` 重复调用只覆盖指针）。

### 3.3 服务接口：PIMPL + 带上下文的回调

```cpp
// src/services/ble_uart_service.h —— 不再出现任何 BLE 栈类型
class BleUartService : public BackgroundService {
public:
    BleUartService();
    ~BleUartService() override;
    void begin() override;
    void tick() override;
    void setBaud(long baud);
    long baud() const;
    struct Sink { void* ctx; void (*fn)(void* ctx, const char* text); };
    void setTextSink(Sink s);          // ctx 让 App 无需手动 clear 也能安全判活
    bool connected() const;
private:
    struct Impl;                       // BLE 对象、特征值、回调全在这里
    std::unique_ptr<Impl> impl_;
};
```

- **P6/P7 解决**：`src/drivers/ble_link.cpp` 是唯一 include BLE 栈的 TU；`sim/sdl/shim` 的 6 个 BLE 假头从「参与编译所有 App」收缩到「只服务一个 TU」，将来可用一条接口替身替代。
- 验收要盯：`unique_ptr` 引入一次堆分配（BLE 服务一份），相对 RAM 18.4% 可忽略；若坚持零堆，改 `Impl impl_;` 前置声明 + `std::optional` 放置（多 1 个 sizeof）。

### 3.4 数据去格式化

```cpp
// src/domain/ina_sample.h
struct InaSample {
    float volt = 0, amp = 0, watt = 0, mAh = 0;
    bool  valid = false;
};
// src/domain/fmt.h
const char* fmt_volt(char* buf, size_t n, float v);   // "5.000"
const char* fmt_amp (char* buf, size_t n, float a);   // "0.123"
```

- **P8 解决**：`ina_service.h:17-23` 的 4 个 `char[12/16]` 缓冲删除，服务只存数值；格式化下沉 `domain/fmt`（host 可测）。
- 验收口径：`power_app.cpp` 的显示字符串必须与基线逐字符一致（`verify.sh:231` 已有 INA 数值断言，另加一次文本快照）。

### 3.5 调度节流

```cpp
// src/hal/util.h —— 20 行模板，不引入框架
template <uint32_t PeriodMs>
class Every {
public:
    bool due(uint32_t now) { if (now - last_ < PeriodMs) return false; last_ = now; return true; }
private:
    uint32_t last_ = 0;
};
```

`BackgroundService::tick()` 改为 `tick(uint32_t now_ms)`，服务内替换 `lastSampleMs_` 样板（`ina_service.h:42-48`）。

---

## 4. 施工顺序（6 批，每批可独立编译 / 可回滚）

| 批次 | 内容 | 触碰文件 | 门禁（全绿才提交） |
|------|------|----------|--------------------|
| **B0 基线固化** | 打 tag `refactor-base`；记录 `pio run` 体积（现 Flash 8.4% / RAM 18.4%）、`verify.sh` 全绿输出、关键界面截图 | 无代码改动 | 三项证据存档到 `docs/refactor/baseline/` |
| **B1 地基** | `build.sh:122-137` 手工清单 → `find src -name '*.cpp' ! -name main.cpp`；`src/main_png.c`→`src/assets/images.c`、`src/ui.h`→`src/assets/images.h`；`test/` 归档 | 构建脚本 + 资源 | `pio run` 过；`bash sim/sdl/build.sh && bash sim/sdl/verify.sh` 23 项全绿；固件体积差 <1% |
| **B2 拆目录** | `tool_apps.cpp` 拆 6 个目录（纯移动 + include 修正，逻辑零改动） | apps/** | 同 B1 + 每个 App 进出截图与 B0 基线 `layout_check` 一致 |
| **B3 注册表/导航** | `catalog.{h,cpp}`、`AppId`、home 遍历 catalog、`Navigator`/`AppContext` 注入 | app.h、app_manager、catalog、home_app、全部 App 的 push 调用 | 同 B1 + 新增单测「catalog 数量==AppId::COUNT、id 唯一、icon 非空」+ 菜单 10 项截图一致 |
| **B4 硬件下沉** | 4a: `pwm_out` + `pulse_counter`；4b: `digipot` + `gpio_out`；4c: `ble_link` PIMPL | drivers/**、apps/**、services/** | 每小步 sim 回归；上板：PWM 频率/占空实测、MCP4017 写 0x2C、BLE 手机连上收发 |
| **B5 数据/调度** | `InaSample` 去格式化、`fmt`、`tick(now_ms)` | domain/**、services/**、power_app | INA 读数与基线偏差 <1%；进出功率页 5 次无采样泄漏（RAM 稳定） |
| **B6 shell 瘦身 + 单测** | boot 动画外移 `shell/boot_app`；`main.cpp` ≤60 行；`tests/host/` 跑 domain 单测 | main.cpp、shell/**、tests/** | main 行数达标；`pio run` + sim + host 单测三绿；上板冒烟清单 7 项过 |

**批次纪律**：一批一个 commit，信息格式 `refactor(B3): catalog as single source of truth`；任一门禁红 → 该批整批 revert，不带着半成品进入下一批。

---

## 5. 验证体系（三层，各管各的）

1. **host 单测**（新增，秒级）：`domain/fmt`、`domain/freq_measure`、catalog 一致性、`Every<>` 节流。纯 C++，不链 LVGL。
2. **sim 端到端**（已有 `sim/sdl/verify.sh`，251 行 / 23 项）：启动链路、9 个界面、手势返回、长按、回调不累积、I2C 扫描、键盘导航、串口回显、数字电位器、布局、频率 ±5%、DSO 非平线、INA 非零。新增 2 项：菜单项数 == catalog 长度、逐项进入并返回。
3. **上板冒烟**（人工，沿用上一轮清单 7 条）：主菜单渲染 → 每图标进 App → 返回 → PWM 输出实测 → BLE 连接 → DSO 波形 → INA 读数。

---

## 6. 风险与对策

| 风险 | 触发点 | 对策 |
|------|--------|------|
| 拆目录后 sim 链接缺文件 | `build.sh` 手工清单 | B1 先改 `find`，再动目录；顺序不能反 |
| ODR 双定义 | 删 `app_registry.h` 内数组定义 | B3 一次性删干净，`git grep "App\* apps\[\]"` 应为空 |
| 注入 `AppContext` 造成构造期互相引用 | App 是函数内 static 单例 | `bind()` 幂等、只存引用；不在构造期调 nav |
| 显示精度回归 | `InaSample` 去格式化 | B5 加文本快照断言，与基线逐字符比对 |
| LVGL 单屏模型限制 | `app_manager.cpp:16,27,105` 三处 `lv_obj_clean(lv_scr_act())` | 本轮**不动**。转场动画/多屏需改每 App 独立 screen + `lv_scr_load_anim`，会推翻全部 App 的坐标假设，单列 P2 |
| PIMPL 引入堆 | BLE 服务一份 | 若上板发现碎片敏感，改 `std::optional<Impl>` 静态放置 |
| 重构悄悄改行为 | 全程 | 每批门禁含「B0 截图/数值快照对比」，不是只求编译过 |

---

## 7. 明确不做（划边界）

- 不引入 RTOS 任务化：当前 60fps 依赖 loopTask 单线程时序（`main.cpp:146-163` 的睡眠策略是为它设计的）。
- 不升级 LVGL 9，不做双缓冲/自绘 SPI（`docs/performance-optimization.md` 已论证收益与成本）。
- 不给每个 App 强制 view/ctrl 二分（见 2.4 判断标准）。
- 不新增「可配置性/扩展点」抽象：`AppContext` 只放现有服务，不预埋未使用字段。
- 不改任何布局坐标、配色、字号 —— `sim/sdl/shim/layout_check.cpp` 是基线。

---

## 8. 需要操作者拍板的 5 个决策点

| 编号 | 决策 | 建议 |
|------|------|------|
| D1 | Voltmeter / DeviceInfo 复用同一 App 实例（a）还是参数化启动（b） | 本轮 (a)，保持行为不变；(b) 列入 P2 |
| D2 | BLE 服务 PIMPL 用 `unique_ptr`（1 次堆）还是 `optional<Impl>`（静态） | 先 `unique_ptr`，上板看 RAM 碎片再定 |
| D3 | 资源目录命名 `src/assets/images.*` 还是 `src/ui/assets.*` | `src/assets/`，与 `ui/` 组件分离 |
| D4 | 是否同时把 `tests/host/` 纳入 `pio test` 流程，还是独立 `make test` | 独立脚本，避免 PIO 把嵌入式 target 拉进来 |
| D5 | B2 拆目录是否连带把 `home_app` 移入 `apps/home/` | 是，一次到位，避免二次移动 |
