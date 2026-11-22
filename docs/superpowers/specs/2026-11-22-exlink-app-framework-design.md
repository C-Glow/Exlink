# Exlink App 框架重构设计

日期：2026-11-22
状态：已确认（操作者批准方案 A）
基线：commit 5417552，固件 1.6M 编译通过

## 目标

可扩展性优先：建立 App 框架（界面栈 + 生命周期 + 后台服务），新增一个 App 只需加一对文件并在注册表加一行，不改框架代码。

## 约束与决策

- App 模型：生命周期 + 后台常驻服务（INA 功率计、BLE 串口）
- 导航：主菜单（10 图标）→ App → 顶部返回键；主菜单常驻栈底
- 节奏：一次性完成全部迁移，编译验证
- 平台：ESP32-S3 / Arduino 核心 3.x（IDF v5.5）/ LVGL 8.x，不升级 LVGL

## 架构

```
src/
├── app/
│   ├── app.h                 # App 基类 + BackgroundService 接口
│   ├── app_manager.h/.cpp    # 界面栈、调度、返回键、onLoop 分发
│   ├── app_registry.h/.cpp   # App 注册数组（唯一框架改动点）
│   ├── services/
│   │   ├── ina_service.h/.cpp
│   │   └── ble_uart_service.h/.cpp
│   └── apps/                 # 每对 .h/.cpp 一个 App
│       ├── home_app          # 主菜单
│       ├── pinmap_app / power_app / pwm_app / i2c_app
│       ├── uart_app / dso_app / freq_app / wireless_app / game_app
├── hal/
│   ├── display.h/.cpp        # TFT init/flush/触摸/按键扫描（原 keypad_read）
│   ├── buzzer.h/.cpp         # 蜂鸣器（替代 buzzer_flag）
│   └── pins.h                # 引脚常量
├── ui/
│   └── ui_common.h/.cpp      # 公共样式、返回栏构建
├── main.cpp                  # ~80 行：hal init → services.begin → app_manager.start
└── main_png.c                # 不动
```

## 核心接口

```cpp
// app.h
class App {
public:
    virtual const char* name() const = 0;
    virtual void onEnter() = 0;          // 建界面、建定时器
    virtual void onExit()  {}            // 删定时器；界面由框架统一 clean
    virtual void onLoop()  {}            // 每帧调用（原 *_task 逻辑）
    virtual ~App() = default;
};

class BackgroundService {
public:
    virtual void begin() = 0;            // setup 时调用
    virtual void tick()  = 0;            // loop 里调用
    virtual ~BackgroundService() = default;
};
```

AppManager：
- `push(App&)` / `pop()`：栈操作；push 自动 `lv_obj_clean(lv_scr_act())` + `onEnter()` + 画返回栏
- 返回栏：标题 = app.name()，左上返回按钮 → pop()
- `loop()`：栈顶 App 的 `onLoop()` + 全部服务的 `tick()`

## 数据流（消灭全局 flag）

- 测量数据：`ina_service.data()` 返回 `InaData`（volt/current/power/mAh 字符串）
- 控件指针：各 App 文件内 static；ui.h 删除约 60 个全局 extern
- 跨模块动作：hal 显式函数（`buzzer.beep()`），废弃 *_flag 轮询
- BLE：常驻服务，无线串口 App 只是它的配置界面（波特率下拉框 → ble_uart_service.setBaud()）

## 迁移映射

| 现有符号 | 去向 |
|----------|------|
| pinmap/power/pwm/i2c/uart/DSO/FREcounter/wireless/game `_init` | 对应 App `onEnter()` |
| btnN_event_cb、slider/keyboard 回调 | 对应 App 内 static 回调 |
| mcp4017/pwm/i2cscan/uart_helper/DSO/FREcount `_task` | 对应 App `onLoop()` |
| ina266_task / BluetoothSerial_task + BLE 回调类 | services/ |
| keypad_read / my_touchpad_read / my_disp_flush / tft | hal/display |
| buzzer_task | hal/buzzer |
| event.c 全部 | 拆入各 App；文件删除 |
| ui.c 12 个 _init | 拆入各 App；文件删除 |

## 验证

1. `pio run` 零 error（门槛），固件体积对比基线 1.6M
2. 上板冒烟清单（操作者执行）：主菜单渲染 → 每个图标进 App → 返回键回主菜单 → PWM 输出实测 → BLE 手机连接 → DSO 波形 → INA 读数

## 风险

- LVGL 定时器悬空指针：onExit 统一删除各 App 自己的 timer，框架兜底
- 迁移遗漏全局引用：编译期暴露，逐个修
- 核心已从 2.x 迁到 3.x（ledcAttachChannel/timerAlarm 等），迁移沿用新 API
