#pragma once
#include <lvgl.h>

/**
 * App 基类：每个界面 App 实现生命周期三段。
 * - onEnter()：构建 LVGL 界面、创建 lv_timer。框架在调用前已 lv_obj_clean(lv_scr_act())。
 * - onExit()：删除本 App 创建的 lv_timer / 释放资源。界面由框架统一 clean。
 * - onLoop()：主循环每帧调用（原 *_task 的轮询逻辑放这里）。
 */
class App {
public:
    virtual const char* name() const = 0;
    virtual void onEnter() = 0;
    virtual void onExit() {}
    virtual void onLoop() {}
    virtual ~App() = default;
};

/**
 * 后台常驻服务：无 UI，setup 时 begin()，每帧 tick()。
 * 例：INA 功率计采样、BLE 无线串口。
 */
class BackgroundService {
public:
    virtual void begin() = 0;
    virtual void tick()  = 0;
    virtual ~BackgroundService() = default;
};
