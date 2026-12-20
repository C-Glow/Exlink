# Exlink

基于 **ESP32-S3** 的手持多功能仪器固件：一块 320×240 触摸屏 + 三向键，把引脚图、数控电源、PWM、串口、I2C 扫描、简易示波器、频率计、BLE 串口、BLE OTA 升级、小游戏和设备设置装进同一个界面框架。

固件用 **PlatformIO + Arduino + LVGL 8.2**，但整套 UI 与业务代码同时能在 PC 上以 **SDL3 仿真器**跑起来（同一份源码、同分辨率、同 `lv_conf.h`），因此界面改动不必上板就能验证。

---

## 概览

| 项 | 内容 |
|---|---|
| 主控 | ESP32-S3，16 MB Flash，PSRAM（`-DBOARD_HAS_PSRAM`），分区表 `my.csv`（双 OTA 槽 `ota_0` / `ota_1`，各 7 MB） |
| 显示 | ST7789 SPI 面板 320×240，RGB565 |
| 触摸 | CST816T（I2C） |
| 输入 | 三向键（左 / 右 / 按下）+ 触摸屏，带按键提示音 |
| 框架 | LVGL 8.2（`lib/lvgl` 全量源码随仓库） |
| 工具链 | PlatformIO `espressif32`、`espressif32-devkitc-1`、Arduino 3.x |
| PC 仿真 | SDL3 后端，clang++ 构建，产物 `sim/sdl/out/exlink_sim.exe` |
| 分层 | `hal` → `drivers` → `domain` / `services` → `apps` → `shell`，由 `tools/check_layers.py` 在构建期强制 |

---

## 功能

主菜单 4 列布局，图标来自 `src/assets/` 下的图片资源；同一条目可有第二个菜单入口（`Voltmeter` → DC POWER、`Device` → PIN MAP）。

| App | 作用 | 实现要点 |
|---|---|---|
| **HOME** | 主菜单 | 支持 4 列网格与单列纵向列表两种桌面布局，几何由 `domain/menu_model.h` 决定，App 与布局测试同源 |
| **PIN MAP** | 引脚对照图 | 26 个徽章分两排，颜色区分功能组（电源 / 地 / UART / 控制） |
| **DC POWER** | 数控电源 | MCP4017 数字电位器（I2C），预设与 `+/-` 走同一条写路径；INA226 反馈电压/电流/功率 |
| **PWM OUT** | 可调 PWM 输出 | LEDC，频率/占空比可调 |
| **UART** | 串口助手 | `hal/serial` 唯一 owner，收发双向 |
| **I2C SCAN** | 总线扫描 | 板侧排针独立总线（SDA 7 / SCL 6），扫外部器件 |
| **Simple DSO** | 简易示波器 | `hal/adc_stream` 分批采样 + 环形缓冲，不阻塞 UI |
| **FRE Count** | 频率计 | PCNT 脉冲计数 → `domain/freq_measure`（窗口是参数，不是魔法数） |
| **BLE UART** | 蓝牙串口 | NUS（6E400001-…）风格 UUID，兼容手机端串口 App；第三方 BLE 类型只在 `drivers/ble_link.cpp` 内出现 |
| **2048** | 小游戏 | 纯逻辑在 `domain/game2048`（可 host 单测），界面在 `apps/game2048`，手势滑动驱动盘面 |
| **Settings** | 设备设置 | 按键提示音开关、三档音量、桌面布局（GRID / LIST）、恢复默认，底部 `OTA Upgrade` 进入升级页；`services/settings` 持久化到 NVS，提示音设置驱动 `hal/buzzer`（LEDC ch1） |
| **OTA Upgrade** | BLE 固件升级 | 双 App 分区通过网页端 Web Bluetooth 上传 `firmware.bin`；单槽写入、重启切槽，稳定运行 10 秒后确认，试启动超过 3 次失败回滚旧槽；仅从 Settings 进入，不占主菜单图标 |

---

## 硬件接线

引脚常量集中在 [`src/hal/pins.h`](src/hal/pins.h)，改板只动这一个文件。

| 功能 | 器件 / 接口 | 引脚 |
|---|---|---|
| 触摸 | CST816T，I2C | SDA 18 / SCL 21 / RST 16 |
| 三向键 | GPIO，低有效 | LEFT 39 / RIGHT 38 / PUSH 40 |
| 蜂鸣器 | LEDC 通道 1 | 3 |
| PWM 输出 | LEDC 通道 2，8 bit | 5 |
| ADC 采样 | DSO / 电压表 | A: 2 / B: 4 |
| INA226 | I2C（与触摸共总线） | SDA 18 / SCL 21 |
| I2C 扫描总线 | 板侧排针 | SDA 7 / SCL 6 |
| LED | GPIO | 1 |

---

## 架构

`src/` 的一级目录就是层，跨层只能向下，同层只能通过公开头。

| 层 | 目录 | 允许依赖 | 关键约束 |
|---|---|---|---|
| L4 外壳 / 组合根 | `src/main.cpp`、`src/shell/`、`src/app/app_manager.*`、`catalog.*`、`nav.h` | 全部 | 只有这里能拿 `AppManager::instance()` |
| L3 应用 | `src/apps/<name>/` | L2、L1、L0、`ui/`、`assets/` | **不许 include 其它 App** |
| L2 领域 | `src/domain/` | 仅 C++ 标准库 | 零平台头，可用开发机 clang 直接单测 |
| L2 服务 | `src/services/` | L2 domain、L1、L0 | 不碰 LVGL |
| L1 驱动 | `src/drivers/` | L0、L2 domain | 不碰 LVGL（`panel`/`touch` 自身实现除外） |
| L0 抽象 | `src/hal/` | ESP-IDF / Arduino core | 只有 `hal/display.cpp` 可向 `drivers/` 借面板与触摸 |
| UI 支撑 | `src/ui/` | `domain/`、`hal/`、`assets/` | 不放业务 |
| 资源 | `src/assets/` | 无 | 纯数据 |

三条判据（详见 [`docs/refactor/2026-11-27-modular-architecture-final.md`](docs/refactor/2026-11-27-modular-architecture-final.md)）：

1. **一个模块的边界 = 它公开头里出现的类型集合**。头文件泄漏 `BLEDevice`、`lv_obj_t`、`TFT_eSPI`，边界就等于不存在。
2. **规则必须是可执行的 grep**。写在文档里但没人跑的规则，三个月后必然失效 —— 所以有了 `tools/check_layers.py`。
3. **每批改动都要能单独回退**。

`tools/check_layers.py` 以白名单模型检查 6 条规则（R1 跨 App 依赖、R2 domain 纯净、R3 谁可以碰 LVGL、R4 导航单例、R5 BLE 类型不外泄、R6 禁止 `../` include），既作 PlatformIO pre 脚本（违规即中断构建），也可单独跑：

```bash
python tools/check_layers.py      # 0 violations 才放行
python tools/check_layers.py -v   # 逐条打印判定过程
```

---

## 目录结构

```
src/
├── main.cpp             固件入口：HAL 初始化 → 开机动画 → 服务启动 → 主循环
├── app/                 App 基类、上下文注入、导航、App 注册表
│   ├── app.h app_context.h nav.h
│   ├── app_manager.*    App 栈与生命周期
│   └── catalog.*        kAppCatalog：唯一一份"有哪些 App"
├── apps/                12 个 App，一目录一个
├── domain/              纯计算层（单位、INA 换算、频率、格式化、菜单几何、SPSC 环、2048、设置档位、OTA 协议帧、启动回滚判定）
├── services/            有状态服务（ina、ble_uart、serial_router、settings、ota）
├── drivers/             器件驱动（ST7789、CST816T、MCP4017、INA、PCNT、LEDC、BLE、按键、OTA Flash）
├── hal/                 板级抽象（i2c_bus、serial、log、adc_stream、display、buzzer、perf、pins）
├── ui/                  共用 UI 组件
└── assets/              图标与图片资源

sim/sdl/                 PC 仿真器：同一份 src 编译，硬件层换成模型
├── build.sh run.sh verify.sh
├── sim_main.cpp         逐行对应固件 main.cpp
└── shim/                Arduino/LVGL/ESP-IDF 的模拟实现与设备模型

tests/host/              domain 层 host 单测（不需要板子与仿真器）
tools/check_layers.py    分层依赖检查
tools/ble_ota_web/       BLE OTA 网页端与本地静态服务启动脚本（start_web_ota.bat）
docs/                    架构方案、重构记录、性能优化
lib/                     第三方源码（LVGL、INA 等）
```

---

## 日志

统一走 `src/hal/log.{h,cpp}`，源码里不再直接 `Serial.print`：

```cpp
#include "hal/log.h"

hal::log::info("INA", "ready");                     // 状态变化
hal::log::warn("POT", "write failed, err=%u", e);   // 异常但已降级/重试
hal::log::error("BLE", "createServer failed");      // 功能不可用
hal::log::debug("NAV", "back to %s", name);         // 细节追踪，默认不输出
```

- 格式：`[<开机毫秒>][I][TAG] 正文`，等级为 `E/W/I/D`，TAG 是模块名（BOOT / DISP / I2C / KEYS / TOUCH / POT / PWM / PCNT / BLE / INA / UART / NAV / PWR / OTA）。
- 默认级别 Info。编译期 `-DEXLINK_LOG_LEVEL=0..3` 改默认值，运行期 `hal::log::set_level()`；低于当前级别的调用直接返回，不格式化也不占串口。
- 开机横幅记录编译时间、复位原因、heap/PSRAM 余量：确认烧的是哪一版固件、上一次为什么重启，都从这几行看。
- 单条硬上限 100 字节（含换行），超长截断而不分片；整行在栈上拼好后一次写出，避免多任务下两行字节互相穿插。
- 禁止在 ISR 和 BLE 回调（NimBLE 任务）里调用 —— 底层是阻塞式 UART 写；接收侧丢弃计数在 `ble_uart` 的 tick 里限频上报。
- `hal/perf` 的 `[perf] ...` 输出保持原格式，不被日志模块接管（格式被 `perf.h` 与本文档引用）。
- 日志与 UART 工具、BLE 桥共用 UART0：工具占用串口期间日志仍会插进数据流。需要干净透传时把级别降到 Error。
- 仿真器把输出槽接到控制台（`hal::log::set_sink`）—— 仿真里的 UART0 属于「固件噪声」，不接槽的话日志会随 `--quiet` 一起消失，自检就断言不到启动链路。

---

## 快速开始

### 固件

```bash
pio run -e esp32s3                 # 编译（会先跑 check_layers.py）
pio run -e esp32s3 -t upload       # 烧录
pio device monitor -b 115200       # 串口日志；运行时发 'P' 打印帧率与分段耗时
```

### PC 仿真器（Windows / MSYS，需要 SDL3 开发包与 clang++）

```bash
bash sim/sdl/build.sh              # 增量构建，产物 sim/sdl/out/exlink_sim.exe
bash sim/sdl/run.sh                # 开窗口
bash sim/sdl/run.sh --app "DC POWER"          # 直接进某个界面
bash sim/sdl/run.sh --frames 120 --shot out.bmp   # 跑 120 帧后截图退出
```

窗口内操作：

| 键 | 作用 |
|---|---|
| 鼠标左键 | 触摸（点按钮、拖列表、滑动） |
| ← / → | 三向键左右（列表焦点） |
| 空格 / 回车 | 三向键按下（确认） |
| 滚轮 | 快速翻列表 |
| 1…9 | 跳到第 N 个 App（`kAppCatalog` 顺序） |
| R | 回主菜单 |
| F1 / F2 / F3 / F4 | 电源输出开关 / BLE 连接切换 / 串口注入一行 / 切换模拟波形 |
| S | 截屏到 `sim/sdl/out/` |
| P | 打印当前屏幕控件矩形 |
| ESC | 退出 |

### BLE OTA 固件升级

双 App 分区（`ota_0` / `ota_1`，各 7 MB），通过网页端 Web Bluetooth 上传 `.bin` 固件，无需串口线。
**首次切换到双分区布局必须用 USB 线烧录一次**（`pio run -e esp32s3 -t upload` 会写入新分区表和 `ota_0`），之后才能使用 OTA；单次 OTA 只更新当前未运行的 App 分区。

1. 用 `pio run -e esp32s3` 生成 `firmware.bin`（`.pio/build/esp32s3/firmware.bin`）。
2. 设备进入 **Settings → OTA Upgrade**，点击 **Start Update**，在 120 秒内用电脑端 Chrome / Edge 完成上传。
3. 双击 `tools/ble_ota_web/start_web_ota.bat` 一键启动：脚本自动查找本机 Python 3、启动本地静态服务并打开默认浏览器（默认从 8000 起选择空闲端口，仅监听 `127.0.0.1`，需本机已安装 Python 3）。若默认浏览器不支持 Web Bluetooth，请把脚本打印的 `http://localhost:<端口>/` 复制到 Chrome / Edge 打开；也可手动运行 `py -3 tools/ble_ota_web/serve_ota.py`。Web Bluetooth 要求 `localhost` 或 HTTPS，直接双击 `index.html` 不可用。
4. 网页点 **Connect** 选择设备（广播名 `Exlink`，UUID 以 `7e11a000` 开头），选择刚生成的 `firmware.bin` 后点 **Start Upload**。
5. 等待 `DONE`，设备自动重启进入新分区；新固件稳定运行 10 秒后自动确认，否则最多 3 次试启动失败后回滚到旧分区。
6. 首次升级前后版本号一致属正常（同一份 `firmware.bin`）；升级到更新构建时改 `platformio.ini` 的版本号即可在页面看到版本变化。

固件协议与网页端无需安装依赖；网页只读取文件字节，不保存文件内容。`--ota-selftest` 可在 PC 仿真器上端到端验证协议与启动切换：

```bash
bash sim/sdl/build.sh
./sim/sdl/out/exlink_sim.exe --fast --app "OTA" --autopilot ota-page --ota-selftest --frames 900
```

### 验证

```bash
bash tests/host/run.sh             # domain 层单测：秒级，改一行逻辑就能跑
bash sim/sdl/verify.sh             # 仿真器自检：逐界面出图 + 断言数值/布局/导航
bash sim/sdl/verify.sh -v          # 失败项附带产物路径
```

`verify.sh` 覆盖：启动链路、每个 App 的进入与截图、数字键 1…9 落点、导航栈深度钳制、布局无重叠无越界、频率计读数、示波器波形、INA 链路、主菜单拖动的重绘量。

### 实测（本机，2026-12-21）

| 命令 | 结果 |
|---|---|
| `bash tests/host/run.sh` | **229 checks, 0 failures** |
| `bash sim/sdl/verify.sh` | **通过 47 项，FAIL 0** |
| `py -3 tools/check_layers.py` | 106 文件 / 319 处 include，**0 违规** |
| `pio run -e esp32s3` | **SUCCESS**，RAM 103276 B（31.5%），Flash 1342938 B / 7340032 B（18.3%） |

---

## 新增一个 App

1. 建 `src/apps/<name>/<name>_app.{h,cpp}`，实现 `app.h` 的接口，只依赖 `AppContext`；头文件声明 `App* <name>_create();`，实现为 `return new (std::nothrow) XxxApp;`（不要写 Meyers 单例）。构造函数只初始化成员、不碰 LVGL/硬件/服务，副作用全部放 `onEnter()`，外部登记（如 BLE sink、串口消费权）在 `onExit()` 撤销；LVGL 事件回调通过 `user_data` 取当前实例，不要依赖静态实例。
2. 在 `src/app/app.h` 的 `AppId` 加枚举值，在 `src/app/catalog.cpp` 的 `kAppCatalog` 加一条（工厂列填 `&<name>_create`；`AppId::COUNT` 与表长由 `static_assert` 对齐）。
3. 纯逻辑放 `src/domain/`，并在 `tests/host/` 加 `test_<name>.cpp`（`run.sh` 自动发现，不用改脚本）。
4. 需要图标就往 `src/assets/` 加位图并在 `icons.h` 声明。
5. 补 `sim/sdl/shim/sim_autopilot.cpp` 的界面脚本与 `sim/sdl/verify.sh` 的用例（截图 + 断言），让新界面进入无人值守自检。

App 实例生命周期：`start` / `push` / `pop` 每次进入都会调用对应工厂新建实例；框架先调用当前实例的 `onExit()`，再销毁实例并清屏，然后激活新实例（`pop` 恢复父页面同样新建）。栈里只记 `AppId`，任一时刻只有一个承载界面的 App 实例（`AppManager` 自身仍为单例）。成员变量是本次会话状态，每次进入从初始值开始；跨进入要保留的数据放 `services/`（如设置、BLE 波特率）或文件级静态（如 2048 最高分），并在注释里写明有意保留。例：UART 波特率每次进入回默认 115200；PWM 运行状态、I2C 扫描结果、DSO 采样计数每次进入重新开始。

---

## 文档

| 文档 | 内容 |
|---|---|
| [`docs/refactor/2026-11-27-modular-architecture-final.md`](docs/refactor/2026-11-27-modular-architecture-final.md) | 分层方案定稿 + 施工记录（模块契约、并发模型、七条硬规则） |
| [`docs/performance-optimization.md`](docs/performance-optimization.md) | 实机流畅度：SPI 刷屏 / ADC / INA 采样三道瓶颈与对应优化 |
| [`docs/superpowers/specs/2026-11-22-exlink-app-framework-design.md`](docs/superpowers/specs/2026-11-22-exlink-app-framework-design.md) | App 框架设计初稿 |
| [`docs/superpowers/specs/2026-12-20-exlink-app-per-entry-instance-design.md`](docs/superpowers/specs/2026-12-20-exlink-app-per-entry-instance-design.md) | App 按次进入新建实例的生命周期设计 |
| [`docs/superpowers/specs/2026-12-20-exlink-ble-ota-design.md`](docs/superpowers/specs/2026-12-20-exlink-ble-ota-design.md) | BLE OTA 设计：双分区、GATT 协议、流控与回滚 |
| [`src/domain/README.md`](src/domain/README.md) | 纯计算层的契约与单测方式 |
| [`sim/sdl/README.md`](sim/sdl/README.md) | 仿真器实现细节与 shim 模型 |
