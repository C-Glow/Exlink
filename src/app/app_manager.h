#pragma once
#include "app.h"
#include "app/app_context.h"
#include "app/catalog.h"
#include "app/nav.h"
#include "hal/input_events.h"

/**
 * @brief 界面栈与调度器，同时是 Navigator 的唯一实现。
 *
 * 主菜单常驻栈底，不被 pop。返回方式为右滑手势或长按 PUSH 键；
 * 子界面按无顶栏坐标排布，因此不绘制返回顶栏。
 */
class AppManager : public Navigator {
public:
    /** @brief 获取进程级单例。 */
    static AppManager& instance();

    /** @brief 注册后台服务；容量满或空指针时忽略。 */
    void registerService(BackgroundService* svc);

    /// @name Navigator 接口
    /// @{
    void start(AppId home) override;
    void push(AppId id) override;
    void pop() override;
    bool at_home() const override { return depth_ <= 1; }
    int  depth()   const override { return depth_; }
    const char* current_name() const override;
    /// @}

    /** @brief 主循环每帧调用：驱动栈顶 App 与所有后台服务。 */
    void loop(uint32_t now_ms);

    /** @brief 给当前屏幕及其控件树挂载返回手势。 */
    void enableSwipeBack();

    /** @brief 返回栈顶 App；空栈返回 nullptr。 */
    App* current() { return depth_ ? stack_[depth_ - 1] : nullptr; }

    /// @name AppContext::nav 回调实现
    /// @{
    static void nav_push(uint8_t app_id, void* self);
    static void nav_pop(void* self);
    static bool nav_at_home(void* self);
    /// @}

    /** @brief 是否位于主菜单。 */
    static bool atHome() { return instance().at_home(); }

private:
    AppManager();

    void enter(AppId id);

    static void gesture_cb(lv_event_t* e);
    static void longPressBack_cb(lv_event_t* e);
    static void press_cb(lv_event_t* e);      ///< 记录按下点，供拖动判定
    static void pressing_cb(lv_event_t* e);   ///< 拖动超过阈值时吞掉本次触摸

    /// 主菜单 + 两级子页 + 余量；定长数组避免运行时堆分配引起延迟抖动。
    static constexpr int kMaxDepth = 4;
    App* stack_[kMaxDepth] = {};
    int  depth_ = 0;

    BackgroundService* services_[4] = {};
    int serviceCount_ = 0;

    /// 屏幕对象持久存在，回调只绑定一次，避免重复绑定导致一次手势多次 pop。
    bool swipeBound_ = false;

    /// 点击与拖动的位移阈值（px）；无滚动对象时 LVGL 不会因位移取消 CLICKED。
    static constexpr int32_t kTapSlopPx = 12;
    lv_point_t pressPt_ = {0, 0};

    AppContext ctx_;   ///< 传给 App 的导航上下文
};
