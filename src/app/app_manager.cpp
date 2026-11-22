#include "app_manager.h"
#include "ui/ui_common.h"

AppManager& AppManager::instance() {
    static AppManager mgr;
    return mgr;
}

void AppManager::registerService(BackgroundService* svc) {
    services_.push_back(svc);
}

void AppManager::start(App& home) {
    stack_.clear();
    stack_.push_back(&home);
    lv_obj_clean(lv_scr_act());
    home.onEnter(); // 主菜单不画返回栏
}

void AppManager::push(App& app) {
    if (!stack_.empty()) stack_.back()->onExit(); // 暂停前一个（界面随 clean 消失）
    stack_.push_back(&app);
    lv_obj_clean(lv_scr_act());
    app.onEnter();
    buildTopBar(app.name());
}

void AppManager::pop() {
    if (stack_.size() <= 1) return; // 栈底主菜单不可弹出
    App* leaving = stack_.back();
    leaving->onExit();
    stack_.pop_back();
    lv_obj_clean(lv_scr_act());
    stack_.back()->onEnter();
}

void AppManager::buildTopBar(const char* title) {
    topBar_ = ui_common::buildTopBar(lv_scr_act(), title, atHome(), backBtn_cb);
}

void AppManager::backBtn_cb(lv_event_t* e) {
    (void)e;
    instance().pop();
}

void AppManager::loop() {
    if (current()) current()->onLoop();
    for (auto* svc : services_) svc->tick();
}
