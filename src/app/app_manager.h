#pragma once
#include "app.h"
#include <vector>

/**
 * AppManager：界面栈 + 调度器。
 * - start(home)：以主菜单为栈底启动。
 * - push(App&)：clean 当前屏幕 → onEnter → 画返回栏。
 * - pop()：onExit → clean → 恢复栈顶前一个 App 的 onEnter。
 * - loop()：主循环里调用；分发栈顶 App 的 onLoop 与所有服务的 tick。
 * 主菜单常驻栈底，不被 pop。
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

    App* current() { return stack_.empty() ? nullptr : stack_.back(); }
    bool atHome()  const { return stack_.size() <= 1; }

private:
    AppManager() = default;

    void buildTopBar(const char* title);
    static void backBtn_cb(lv_event_t* e);

    std::vector<App*> stack_;
    std::vector<BackgroundService*> services_;
    lv_obj_t* topBar_ = nullptr;
};
