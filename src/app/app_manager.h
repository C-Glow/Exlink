#pragma once
#include "app.h"
#include <vector>

/**
 * AppManager：界面栈 + 调度器。
 * - start(home)：以主菜单为栈底启动。
 * - push(App&)：clean 当前屏幕 → onEnter → 挂滑动手势。
 * - pop()：onExit → clean → 恢复栈顶前一个 App 的 onEnter。
 * - loop()：主循环里调用；分发栈顶 App 的 onLoop 与所有服务的 tick。
 * 主菜单常驻栈底，不被 pop。
 *
 * 返回方式：向右滑动手势 + 长按 PUSH 键（同原固件）。
 * 不画返回顶栏：子界面内容原本就按「无顶栏」的坐标排布（从 y=5/y=10 起），
 * 加一条 26px 的顶栏会把标题、读数、按钮全部压住。
 */
class AppManager {
public:
    static AppManager& instance();

    void registerService(BackgroundService* svc);
    void start(App& home);
    void push(App& app);
    void pop();

    // 主循环调用
    void loop();

    // 向右滑动返回（原版 event_handler_back 的 delta_x > SWIPE_THRESHOLD 行为）
    void enableSwipeBack();          // 在 push 后为当前屏幕挂上滑动手势
    static constexpr int32_t SWIPE_THRESHOLD = 60;

    App* current() { return stack_.empty() ? nullptr : stack_.back(); }
    bool atHome()  const { return stack_.size() <= 1; }
    int  depth()   const { return (int)stack_.size(); }

private:
    AppManager() = default;

    static void gesture_cb(lv_event_t* e);
    static void longPressBack_cb(lv_event_t* e);

    std::vector<App*> stack_;
    std::vector<BackgroundService*> services_;
};
