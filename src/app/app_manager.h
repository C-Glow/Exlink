#pragma once
#include "app.h"
#include "app/app_context.h"
#include "app/catalog.h"
#include "app/nav.h"
#include "hal/input_events.h"   // EXLINK_EVENT_BACK_LONGPRESS（HAL 与外壳共用的事件码）

/**
 * AppManager：界面栈 + 调度器，同时是 Navigator 的唯一实现。
 * - start(AppId)：以主菜单为栈底启动。
 * - push(AppId)：clean 当前屏幕 → onEnter → 挂滑动手势。
 * - pop()：onExit → clean → 恢复栈顶前一个 App 的 onEnter。
 * - loop()：主循环里调用；分发栈顶 App 的 onLoop 与所有服务的 tick。
 * 主菜单常驻栈底，不被 pop。
 *
 * 返回方式：向右滑动手势 + 长按 PUSH 键（同原固件）。
 * 不画返回顶栏：子界面内容原本就按「无顶栏」的坐标排布（从 y=5/y=10 起），
 * 加一条 26px 的顶栏会把标题、读数、按钮全部压住。
 */
class AppManager : public Navigator {
public:
    static AppManager& instance();

    void registerService(BackgroundService* svc);

    // ---- Navigator ----
    void start(AppId home) override;
    void push(AppId id) override;
    void pop() override;
    bool at_home() const override { return depth_ <= 1; }
    int  depth()   const override { return depth_; }
    const char* current_name() const override;

    // 主循环调用
    void loop(uint32_t now_ms);

    // 向右滑动返回（原版 event_handler_back 的 delta_x 判定；滑块阈值由
    // LVGL 的 gesture_limit 决定，见 display.cpp 的 indev 驱动注册）
    void enableSwipeBack();          // 给当前屏幕及其控件树装滑动手势

    App* current() { return depth_ ? stack_[depth_ - 1] : nullptr; }

    // AppContext::nav 的三个回调实现（App 侧只拿到函数指针）
    static void nav_push(uint8_t app_id, void* self);
    static void nav_pop(void* self);
    static bool nav_at_home(void* self);

    // AppContext 里只有 AppManager 的地址；App 的 set_context 收到它，
    // 需要跳转时把 self 原样回传给 nav.push。
    static bool atHome() { return instance().at_home(); }

private:
    AppManager();

    void enter(AppId id);

    static void gesture_cb(lv_event_t* e);
    static void longPressBack_cb(lv_event_t* e);
    static void press_cb(lv_event_t* e);      /* 记按下点，供拖动判定 */
    static void pressing_cb(lv_event_t* e);   /* 移动超阈值 → 吞掉这次触摸 */

    /**
     * 栈深上限 4：主菜单 + 子页 + 子页 + 余量，够现有 9 个 App 用。
     * 用定长数组而不是 std::vector —— 只有 4 个指针，省掉堆分配与 24 字节
     * vector 头，也避免 push 时在堆上 reallocate 引发不可预期的延迟抖动。
     */
    static constexpr int kMaxDepth = 4;
    App* stack_[kMaxDepth] = {};
    int  depth_ = 0;

    BackgroundService* services_[4] = {};
    int serviceCount_ = 0;

    /* 屏幕级事件只能挂一次：lv_scr_act() 是持久对象，
     * lv_obj_clean() 只删子对象、不删屏幕本身，
     * 若不记录就会每次 push 都重复挂回调 → 一次手势触发多次 pop。 */
    bool swipeBound_ = false;

    /* 拖动判定：按下点 + 阈值。界面里没有可滚动对象，LVGL 不会因为"手指移动过"
     * 就放弃 CLICKED，只能自己拦（详见 pressing_cb）。 */
    static constexpr int32_t kTapSlopPx = 12;
    lv_point_t pressPt_ = {0, 0};

    AppContext ctx_;   // 传给 App 的导航上下文，构造时填好函数指针
};
