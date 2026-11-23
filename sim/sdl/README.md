# Exlink PC 仿真环境（SDL3）

在 PC 上跑**同一份固件代码**：LVGL 8.2 全量源码、`src/app/**` 的每个 App、`src/ui`、
`src/hal/buzzer.cpp`、`main_png.c` 图片资源全部原样编译，只有硬件层换成模型。
`320x240 / RGB565 / 16bit`，与真机同分辨率、同颜色深度、同 `lv_conf.h`。

```
sim/sdl/
├── build.sh              构建（增量，12 路并行）
├── run.sh                运行
├── verify.sh             无人值守自检（出图 + 断言）
├── lv_conf.h             接固件 lib/lvgl/lv_conf.h，仅放宽 assert/log
├── sim_main.cpp          入口，逐行对应固件 src/main.cpp
├── shim/                 硬件替身
│   ├── Arduino.h         Serial / millis / GPIO / ledc / String / 位宏
│   ├── Wire.h + shim_wire.cpp        虚拟 I2C 总线（Wire / Wire1）
│   ├── sim_devices.cpp   MCP4017 / INA226 / CST816T 寄存器模型
│   ├── sim_pcnt.cpp      PCNT 计数器（累积语义）
│   ├── sim_hw.cpp/h      ADC 波形、数控电源、串口队列、BLE 状态
│   ├── sim_autopilot.cpp 无人值守的点击/按键脚本
│   ├── hal/display.h     替换 src/hal/display.h（接口一致）
│   ├── hal_display_sdl.cpp  SDL3 窗口 + LVGL disp/indev 注册
│   ├── BLEDevice.h 等   BLE API 替身
│   ├── driver/pcnt.h     ESP-IDF PCNT
│   ├── esp32-hal-ledc.h  LEDC
│   ├── binary.h          B0..B11111111（INA 库用 B111）
│   └── WProgram.h        老 Arduino 头（INA 库兼容分支）
└── out/                  产物：exlink_sim.exe + SDL3.dll + 截图
```

## 快速开始

```bash
bash sim/sdl/build.sh          # 首次约 40 秒（233 个 LVGL 源文件并行编译）
bash sim/sdl/run.sh            # 开窗口，鼠标直接点
```

SDL3 自动从 `D:/PATH/SDL/SDL3-3.2.28/x86_64-w64-mingw32` 找，
也可 `EXLINK_SDL=/path/to/SDL3 bash sim/sdl/build.sh` 指定。

## 窗口里的操作

| 输入 | 对应真机 |
|---|---|
| 鼠标左键 | 触摸（点击、拖动列表） |
| ← / → 或 PgUp / PgDn | 三向键的左/右（`lv_group` 焦点） |
| 空格 / 回车 | 三向键的按下（确认） |
| 从左向右拖动 | 返回上一级（真机就是这个手势，没有返回按钮） |
| 滚轮 | 快速上下翻列表 |
| `1`..`9` | 直接跳到第 N 个 App（跳过开机动画） |

仿真专用快捷键（固件里没有）：

| 键 | 作用 |
|---|---|
| `R` | 回主菜单 |
| `F1` | 数控电源输出开/关 |
| `F2` | BLE 连接状态切换 |
| `F3` | 往串口 RX 注入一行测试数据 |
| `F4` | 切换模拟输入波形（2Hz / 50Hz / 0.5Hz） |
| `S` | 截屏到 `sim/sdl/out/frame_NNNN.bmp` |
| `P` | 打印当前屏幕的控件树与矩形（排查排版） |
| `ESC` | 退出 |

## 命令行

```bash
./exlink_sim.exe                              # 正常跑
--app "DC POWER"                              # 直接进某个界面
--frames 120 --shot-frame 115 --shot a.bmp    # 跑 120 帧、第 115 帧截图后退出
--dump 60                                     # 第 60 帧打印控件树
--layout 30                                   # 第 30 帧做布局体检
--inject "HELLO" --inject-at 30               # 第 30 帧往串口 RX 注入一行
--autopilot i2c-scan                          # 自动点 SCAN 按钮
--fps 120                                     # 目标帧率（默认 60）
--fast                                        # 无人值守快进（出图 / CI，见下）
--quiet                                       # 关掉固件串口输出
```

`--autopilot` 现有场景：`i2c-scan`（点扫描）、`back`（滑动返回）、`uart-rx`（点 OPEN）、
`keys`（三向键走两格再确认）、`power-presets`（点 11V/5V/3V3）。

## 性能

运行时会每 2 秒打印一行分段统计：

```
[perf] fps=60.6 avg=16.49ms min=16.21ms max=16.67ms | lvgl=0.0% upload=0.0% present=0.7% event=0.1%
```

| 指标 | 含义 |
|---|---|
| `fps` | 实际帧率（贴着 `--fps` 设的目标） |
| `lvgl` | `lv_timer_handler()` 占比（LVGL 画 UI 的开销） |
| `upload` | `SDL_UpdateTexture` 占比（帧缓冲 → GPU） |
| `present` | `SDL_RenderPresent` 占比 |
| `event` | 等待下一帧边界的时间（帧尾节流） |
| `input-lag` | 输入事件到达 → LVGL 读到的延迟 |

### 做了哪些优化

| 优化 | 效果 |
|---|---|
| **帧尾节流**代替「事件等待」 | D3D11 窗口模式 present 立即返回，不限速会飙到 197fps 并撕裂。改成帧尾补齐到目标帧间隔 |
| **事件处理前置** | 事件在帧首处理，节流等待放在帧尾 → 输入延迟 0ms（原来 15.5ms = 一整帧） |
| **脏标记跳过纹理上传** | 静态界面 `upload=0.0%`（原来每帧白传 150KB） |
| **flush 整行 memcpy** | 原来每个像素一次边界判断，一帧 76800 次分支 |
| **触摸事件队列** | LVGL 的 indev 是 8ms 轮询，下+抬发生在同一帧时点击会被吞掉。排队后每帧消费一个，按下/抬起都能被看到 |
| **显式选 direct3d11** | 传 `nullptr` 让 SDL 自选可能选到 software 渲染器，它不支持 vsync |

### 实测对比

| | 帧率 | 输入延迟 | CPU |
|---|---|---|---|
| 优化前 | 197fps（撕裂，present 不阻塞） | ~16ms | 空转 |
| 优化后 | 60.6fps（稳定无撕裂） | **0.0ms** | 0.7% |

### 关于 vsync 的实测结论

SDL3 的 `SDL_SetRenderVSync` 在 **D3D11 窗口模式下不阻塞 present**（vsync 由系统合成器异步处理），
所以「调用了 vsync」≠「帧率被限住」。实测三种写法的差异：

| 写法 | 帧率 | 现象 |
|---|---|---|
| 完全不等待（busy-loop） | 197fps | present 立即返回，画面撕裂 |
| `SDL_WaitEventTimeout(16)` | 65fps | 稳定，但每个事件多等 16ms |
| **事件先处理 + 帧尾节流** | **60.6fps** | **稳定且零输入延迟** ← 采用 |

### `--fast` 无人值守模式

出图 / CI 用：关掉帧尾节流，尽快把帧跑完。

```bash
./exlink_sim.exe --app "DC POWER" --frames 400 --fast --shot out.bmp
```

- 400 帧：正常模式 6.7s → 快进模式 0.6s（**快 11 倍**）
- 快进模式下 LVGL 时基用固定 16ms 步进，虚拟时钟同步推进，
  所以频率计这类「按时间」工作的模型依然正确（`--fast` 下仍读到 1024Hz）

自检脚本默认带 `--fast`，整套 23 项跑完约 12 秒。

## 硬件模型

在 `sim/sdl/shim/sim_hw.h` 的 `HwConfig` 里，也可用环境变量初始化：

| 环境变量 | 默认 | 含义 |
|---|---|---|
| `EXLINK_LOAD_OHM` | 2.2 | 数控电源假负载（Ω），电流 = 输出电压 / 负载 |
| `EXLINK_ADC_HZ` | 60 | 示波器/电压表正弦输入频率 |
| `EXLINK_ADC_AMP` | 1500 | 峰值（12bit，峰峰 3000） |
| `EXLINK_PCNT_HZ` | 1000 | 频率计输入的脉冲频率 |
| `EXLINK_POT` | 0x2C | 数字电位器初始位置 |

I2C 上挂了三个器件，`I2C SCAN` 界面能扫到：

| 地址 | 器件 | 模型行为 |
|---|---|---|
| 0x15 | CST816T 触摸 | 只应答地址（真实触摸走 SDL 鼠标） |
| 0x2F | MCP4017 数字电位器 | 写入的位置 → 数控电源输出电压 |
| 0x40 | INA226 功率计 | 按真实寄存器协议应答配置/电压/电流/功率 |

INA226 是**协议级**模型，不是假数据：库的探测流程是「写 RESET → 回读配置寄存器 →
读 DIE ID」，所以模型必须精确返回 `0x4127` 和 `0x2260` 才会被认成 INA226。
电流寄存器 raw = I × 32767 / maxBusAmps，与 `INA.begin(10, 10000)` 的标定一致。
因此功率界面的电压/电流/功率走的是固件真实的换算链路，改固件里的换算系数，
仿真读数会跟着变。

## 与固件的对应关系

| 固件 | 仿真 |
|---|---|
| `src/main.cpp` 的 setup/loop | `sim_main.cpp` 同序启动、同序分发 |
| `src/hal/display.cpp`（TFT_eSPI + CST816T） | `shim/hal_display_sdl.cpp`（SDL 纹理 + 鼠标） |
| `lv_disp_drv_t` 注册、1ms tick | 相同，tick 由帧间隔喂入 |
| `AppManager` / 所有 App / `ui_common` | **原样编译，零改动** |
| ESP32 LEDC / PCNT / BLE / Wire | `shim/` 下的模型 |

绘制缓冲分成两份（`g_draw_buf_mem` 40 行 + `g_fb` 全屏），
刻意复刻真机「小缓冲分块刷屏」的行为，否则布局问题在 PC 上会看不出来。

## 自检

```bash
bash sim/sdl/verify.sh
```

会依次跑启动、主菜单、8 个 App、滑动返回、扫描、串口注入、频率计、示波器，
每步截图到 `out/verify/`，并断言：

- 交互：INA 协议握手、BLE 服务注册、滑动返回、栈底保护、无顶栏、
  I2C 扫到 3 个器件、三向键导航、串口回显、数字电位器写入
- **布局：9 个界面全部「越界 0、重叠 0」**
- 数值：频率计 ≈1000Hz、示波器有波形、功率计链路在线

共 23 项，全过返回 0。

## 布局检查器

`--layout N` 会在第 N 帧跑一遍布局体检，输出三类问题：

| 标记 | 含义 |
|---|---|
| `OUTSIDE` | 控件超出父容器 |
| `SCREEN` | 控件超出 320x240 屏幕 |
| `OVERLAP` | 同级控件矩形相交（文字压图标、压文字） |

可滚动容器内的内容允许超出（会变成滚动），不算问题。

```bash
./exlink_sim.exe --app "DC POWER" --frames 40 --layout 30
```

自检脚本对 9 个界面各跑一次，要求「越界 0、重叠 0」。

## 仿真暴露出的固件缺陷（已修）

这些是仿真跑起来后暴露的**真机缺陷**，不是仿真器自身的问题：

1. **点任意子界面的按钮必崩**（`src/app/apps/tool_apps.cpp`）
   `pwm_app()` / `uart_app()` / `i2c_app()` / `dso_app()` / `freq_app()` / `wireless_app()`
   各自 `static XXX app; return app;`，而事件回调里用的是另一份 `instance()` 的 static 实例。
   两份对象互不相干 → 回调里 `area_` 等成员永远是 nullptr → 点 I2C SCAN 的 SCAN 直接段错误。
   已改为工厂函数统一走 `instance()`。

2. **26px 返回顶栏把内容全压住**（`src/app/app_manager.cpp` / `src/ui/ui_common.cpp`）
   重构时新加了一条 26px 高的顶栏，但所有 App 的内容坐标（y=5 / 10 / 20）都是按
   「无顶栏」排的（原固件本来就没有顶栏，返回靠向右滑动 + 长按 PUSH）。
   结果顶栏盖住标题、读数和按钮。
   已按你的选择**去掉可视化返回按钮与顶栏**，回到原固件的手势返回。

3. **底部 ROW1 徽章超出屏幕 30px**（`src/ui/ui_common.cpp`）
   原固件的底部徽章是 50x35（205+35=240 正好贴底），重构时被并进 `pinBadge()`
   统一成了 21x65 → 205+65=270，直接掉出屏幕。
   已把徽章尺寸参数化：`kBadgeFlat`(50x35) 给底部行，`kBadgeTall`(21x65) 给引脚图。

4. **徽章两行文字上下颠倒并互相压住**（`src/ui/ui_common.cpp`）
   根因是 `lv_obj_create` 的默认样式带约 10px 上下 padding + 1px border，
   35px 高的徽章**内容区算成 -30**，于是 `LV_ALIGN_TOP_MID / BOTTOM_MID`
   参照了错误的内容区，两行文字位置颠倒。
   已加 `lv_obj_set_style_pad_all(rect, 0)` + `border_width 0` 修正。

5. **DC POWER 三个读数互相压住**（`src/app/apps/power_app.cpp`）
   字号 28 的行高是 30px，而三行标签的 y 是 10/35/60（间距只有 25px），
   填入 "5.000" 后标签宽 79px 高 30px，与下一行交叠 390px²。
   （原固件也是 25px 间距，只是标签初始为空、填数后才暴露。）
   已把行距改为 30（8/38/68），与行高对齐。

6. **DSO 的 max/min/vpp 压住波形图**（`src/app/apps/tool_apps.cpp`）
   统计标签在 y=10（高 22px，结束于 32），图表从 y=30 开始 → 交叠 6 行。
   图表下移到 y=34，底部 199 仍让开 y=205 的徽章。

7. **主菜单图标压住文字**（`src/app/apps/home_app.cpp`）
   格子 96x78 放 60x60 图标 + 15px 文字 = 75，几乎贴死；
   且 LVGL 8.2 的 `lv_img_set_zoom` 只改绘制尺寸、不改布局尺寸，
   必须同时 `lv_obj_set_size` 才生效。
   已把图标缩到 49x49（zoom 208/256）并改为绝对坐标定位，图标与文字留 2px 间隙。

## 复现这些问题的通用手法

LVGL 8 的几个坑值得记下来（本次全部踩过）：

- `lv_obj_create` 默认带 padding/border，`lv_obj_get_content_height()` 可能算成负数；
  用 `LV_ALIGN_TOP_MID / BOTTOM_MID` 前先清零。
- `lv_img_set_zoom` 只改绘制，不改布局尺寸，要配 `lv_obj_set_size`。
- 一旦给对象设过 `align`，后续 `lv_obj_set_pos` 会被 align 解释器覆盖；
  要用绝对坐标就先 `lv_obj_set_style_align(obj, LV_ALIGN_DEFAULT)`。
- 文字标签的**初始文本为空**时宽高都是 0，肉眼看不出重叠；
  一旦填入真实数据才暴露。布局检查器要读控件实际文本才有意义。
