#pragma once
#include <cstdint>

#include <lvgl.h>

struct AppContext;

/**
 * @brief 界面 App 基类，定义生命周期接口。
 *
 * 框架调用 onEnter() 前已清空活动屏幕；onExit() 只负责释放 App 自建的资源，
 * 界面对象由框架统一回收。
 */
class App {
public:
    /** @brief App 名称，必须与 kAppCatalog 中的 name 一致。 */
    virtual const char* name() const = 0;
    /** @brief 构建界面并创建定时器等资源。 */
    virtual void onEnter() = 0;
    /** @brief 释放 onEnter() 创建的资源。 */
    virtual void onExit() {}
    /**
     * @brief 每帧回调。
     * @param now_ms 本帧统一时间戳；集中传入可避免各模块自行取时造成节流窗口错位。
     */
    virtual void onLoop(uint32_t now_ms) { (void)now_ms; }
    /** @brief 当前是否允许返回上一页；升级收尾等关键流程可临时拦截全局返回。 */
    virtual bool allow_back() const { return true; }

    /**
     * @brief 注入导航上下文，框架在进入 App 前调用。
     * @param ctx 由组合根持有，生命周期覆盖 App。
     */
    virtual void set_context(const AppContext* ctx) { (void)ctx; }

    virtual ~App() = default;
};

/**
 * @brief 无界面的后台常驻服务接口。
 *
 * setup 阶段调用 begin()，主循环每帧调用 tick()。
 */
class BackgroundService {
public:
    virtual void begin() = 0;
    virtual void tick(uint32_t now_ms) = 0;
    virtual ~BackgroundService() = default;
};
