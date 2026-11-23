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
    enableSwipeBack();
}

void AppManager::enableSwipeBack() {
    // LVGL 8 的手势事件挂在被按下对象的父链上，因此给当前屏幕的每个子对象都挂一份，
    // 保证在界面任意位置向右滑都能返回（原版是把 handler 绑在各个控件上的）。
    lv_obj_t* scr = lv_scr_act();
    lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, nullptr);
    lv_obj_add_event_cb(scr, longPressBack_cb, LV_EVENT_LONG_PRESSED, nullptr);
    uint32_t n = lv_obj_get_child_cnt(scr);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t* child = lv_obj_get_child(scr, i);
        lv_obj_add_event_cb(child, gesture_cb, LV_EVENT_GESTURE, nullptr);
        lv_obj_add_event_cb(child, longPressBack_cb, LV_EVENT_LONG_PRESSED, nullptr);
    }
}

void AppManager::longPressBack_cb(lv_event_t*) {
    // 长按 PUSH 键返回（原版 longpress_event_handler_back 行为）
    if (!instance().atHome()) instance().pop();
}

void AppManager::gesture_cb(lv_event_t* e) {
    lv_obj_t* obj = lv_event_get_target(e);
    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());
    // 只认向右滑；主菜单不响应
    if (dir == LV_DIR_RIGHT && !instance().atHome()) {
        lv_indev_wait_release(lv_indev_get_act());
        (void)obj;
        instance().pop();
    }
}

void AppManager::pop() {
    if (stack_.size() <= 1) return; // 栈底主菜单不可弹出
    App* leaving = stack_.back();
    leaving->onExit();
    stack_.pop_back();
    lv_obj_clean(lv_scr_act());
    stack_.back()->onEnter();
}

void AppManager::loop() {
    if (current()) current()->onLoop();
    for (auto* svc : services_) svc->tick();
}
