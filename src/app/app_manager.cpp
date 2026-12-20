#include "app_manager.h"
#include "ui/ui.h"

#include "hal/log.h"

namespace {

// 手势事件只发给按下的叶子控件，必须让整棵控件树冒泡到屏幕；
// 否则从格子上滑动时屏幕收不到手势，抬手还会补发 CLICKED 误触发该格子。
void bubble_events(lv_obj_t* obj) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
    uint32_t n = lv_obj_get_child_cnt(obj);
    for (uint32_t i = 0; i < n; i++) bubble_events(lv_obj_get_child(obj, i));
}

// 按压点落在可纵向滚动的容器内时，把拖动交给 LVGL 滚动；
// 只有内容已滚到边界或无滚动容器时才吞掉拖动，避免松手误点。
bool can_scroll_vertically(lv_obj_t* obj, int32_t dy) {
    for (lv_obj_t* p = obj; p && lv_obj_get_parent(p); p = lv_obj_get_parent(p)) {
        if (!lv_obj_has_flag(p, LV_OBJ_FLAG_SCROLLABLE)) continue;
        if ((lv_obj_get_scroll_dir(p) & LV_DIR_VER) == 0) continue;
        if (dy > 0) return lv_obj_get_scroll_top(p) > 0;
        if (dy < 0) return lv_obj_get_scroll_bottom(p) > 0;
    }
    return false;
}

} // namespace

AppManager::AppManager() {
    ctx_.nav.push    = &AppManager::nav_push;
    ctx_.nav.pop     = &AppManager::nav_pop;
    ctx_.nav.at_home = &AppManager::nav_at_home;
    ctx_.self        = this;
}

AppManager& AppManager::instance() {
    static AppManager mgr;
    return mgr;
}

void AppManager::registerService(BackgroundService* svc) {
    if (!svc || serviceCount_ >= (int)(sizeof(services_) / sizeof(services_[0]))) return;
    services_[serviceCount_++] = svc;
}

const char* AppManager::current_name() const {
    return (current_ && current_->name()) ? current_->name() : "-";
}

App* AppManager::createApp(AppId id) {
    const AppEntry* e = catalog_find(id);
    if (!e || !e->create) {
        hal::log::error("NAV", "unknown app id=%u", static_cast<unsigned>(id));
        return nullptr;
    }
    App* app = e->create();
    if (!app) {
        hal::log::error("NAV", "create failed id=%u", static_cast<unsigned>(id));
        return nullptr;
    }
    return app;
}

void AppManager::destroyCurrent() {
    if (current_) {
        current_->onExit();
        delete current_;
        current_ = nullptr;
    }
    // 界面对象由框架统一回收；必须放在旧实例 onExit() 之后，避免旧实例再碰已释放的控件。
    lv_obj_clean(lv_scr_act());
}

void AppManager::activate(App* app) {
    app->set_context(&ctx_);
    current_ = app;
    app->onEnter();
    enableSwipeBack();
}

void AppManager::start(AppId home) {
    // 先创建再销毁：创建失败时保留原界面与栈。
    App* app = createApp(home);
    if (!app) return;
    destroyCurrent();
    depth_ = 0;
    stack_[depth_++] = home;
    activate(app);
    hal::log::info("NAV", "enter %s, depth=%d", current_name(), depth_);
}

void AppManager::push(AppId id) {
    if (depth_ >= kMaxDepth) {
        hal::log::warn("NAV", "stack full (%d), drop id=%u", kMaxDepth, static_cast<unsigned>(id));
        return;
    }
    App* app = createApp(id);
    if (!app) return;
    destroyCurrent();
    stack_[depth_++] = id;
    activate(app);
    hal::log::info("NAV", "enter %s, depth=%d", current_name(), depth_);
}

void AppManager::enableSwipeBack() {
    lv_obj_t* scr = lv_scr_act();

    // 屏幕对象不会被 lv_obj_clean() 销毁，回调只绑一次，否则一次滑动会连续 pop。
    if (!swipeBound_) {
        lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, nullptr);
        lv_obj_add_event_cb(scr, press_cb, LV_EVENT_PRESSED, nullptr);
        lv_obj_add_event_cb(scr, pressing_cb, LV_EVENT_PRESSING, nullptr);
        lv_obj_add_event_cb(scr, longPressBack_cb, EXLINK_EVENT_BACK_LONGPRESS, nullptr);
        swipeBound_ = true;
    }

    // 子对象在每次 clean 后重建，需要重新打开冒泡。
    uint32_t n = lv_obj_get_child_cnt(scr);
    for (uint32_t i = 0; i < n; i++) bubble_events(lv_obj_get_child(scr, i));
}

void AppManager::press_cb(lv_event_t*) {
    lv_indev_t* indev = lv_indev_get_act();
    if (indev) lv_indev_get_point(indev, &instance().pressPt_);
}

void AppManager::pressing_cb(lv_event_t*) {
    // 界面没有可滚动对象，LVGL 8 只在触摸滚动过对象时才抑制 CLICKED；
    // 这里主动吞掉超过阈值的拖动，避免滑动后松手误点进 App；
    // 列表主菜单等可滚动容器内的纵向拖动放行给 LVGL，滚动开始后同样不会补发点击。
    lv_indev_t* indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    int32_t dx = p.x - instance().pressPt_.x;
    int32_t dy = p.y - instance().pressPt_.y;
    if (dx * dx + dy * dy <= kTapSlopPx * kTapSlopPx) return;

    // 横向拖动留给手势回调识别返回；纵向拖动可滚动时放行，否则直接吞掉。
    int32_t adx = dx < 0 ? -dx : dx;
    int32_t ady = dy < 0 ? -dy : dy;
    if (ady > adx) {
        lv_obj_t* act = lv_indev_get_obj_act();
        if (act && can_scroll_vertically(act, dy)) return;
        lv_indev_wait_release(indev);
    }
}

void AppManager::longPressBack_cb(lv_event_t*) {
    // 该事件仅由按键扫描代码发送，无需再判断输入设备类型。
    if (!instance().at_home()) instance().pop();
}

void AppManager::gesture_cb(lv_event_t* e) {
    lv_indev_t* indev = lv_indev_get_act();
    if (!indev) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir != LV_DIR_RIGHT) return;

    // LVGL 8 判断是否补发 CLICKED 时不看 gesture_sent，必须吞掉整个触摸序列，
    // 否则从按钮或格子上横滑松手会误触发点击。
    lv_indev_wait_release(indev);

    if (!instance().at_home()) instance().pop();
    (void)e;
}

void AppManager::pop() {
    if (depth_ <= 1) return;
    if (current_ && !current_->allow_back()) return;

    // 触发 pop 时手指仍可能按在屏上，先等到松手，避免 RELEASED/CLICKED
    // 派发给刚重建的界面造成“退出后又进入”。
    lv_indev_t* indev = lv_indev_get_act();
    if (indev) lv_indev_wait_release(indev);

    // 恢复的父页面同样新建实例；创建失败时停在当前界面，栈不变。
    AppId parent = stack_[depth_ - 2];
    App* app = createApp(parent);
    if (!app) return;
    destroyCurrent();
    depth_--;
    activate(app);
    // 保留原 pop 日志格式：设置页、导航等既有自检按 "back to" 断言返回路径。
    hal::log::info("NAV", "back to %s, depth=%d", current_name(), depth_);
}

void AppManager::loop(uint32_t now_ms) {
    if (current_) current_->onLoop(now_ms);
    for (int i = 0; i < serviceCount_; i++) services_[i]->tick(now_ms);
}

void AppManager::nav_push(uint8_t app_id, void*) {
    if (app_id >= (uint8_t)AppId::COUNT) return;
    instance().push((AppId)app_id);
}

void AppManager::nav_pop(void*) {
    instance().pop();
}

bool AppManager::nav_at_home(void*) {
    return instance().at_home();
}
