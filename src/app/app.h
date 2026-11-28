#pragma once
#include <cstdint>

#include <lvgl.h>

struct AppContext;

/**
 * App 基类：每个界面 App 实现生命周期三段。
 * - onEnter()：构建 LVGL 界面、创建 lv_timer。框架在调用前已 lv_obj_clean(lv_scr_act())。
 * - onExit()：删除本 App 创建的 lv_timer / 释放资源。界面由框架统一 clean。
 * - onLoop(now_ms)：主循环每帧调用（原 *_task 的轮询逻辑放这里）。
 *   时间由框架传入而不是各 App 自己调 millis()：同一帧里所有模块看到同一个
 *   "现在"，否则先后取到的毫秒数可能差 1~2ms，节流窗口就会错位。
 */
class App {
public:
    virtual const char* name() const = 0;
    virtual void onEnter() = 0;
    virtual void onExit() {}
    virtual void onLoop(uint32_t now_ms) { (void)now_ms; }

    /**
     * 框架在 push/start 前注入导航上下文。只有需要跳转的 App（目前是主菜单）
     * 覆盖它，其余走这个空实现 —— 编译器会把没被覆盖的间接调用直接省掉。
     *
     * 不引入 ContextAware 抽象基类 + dynamic_cast：只有一份实现，RTTI 换不来什么。
     */
    virtual void set_context(const AppContext* ctx) { (void)ctx; }

    virtual ~App() = default;
};

/**
 * 后台常驻服务：无 UI，setup 时 begin()，每帧 tick(now_ms)。
 * 例：INA 功率计采样、BLE 无线串口。
 */
class BackgroundService {
public:
    virtual void begin() = 0;
    virtual void tick(uint32_t now_ms) = 0;
    virtual ~BackgroundService() = default;
};
