#include "app_manager.h"
#include "ui/ui.h"

#include "hal/log.h"

namespace {

/* 递归给整棵控件树加 EVENT_BUBBLE。
 *
 * 手势事件的发送目标是「按下时命中的那个叶子控件」，要靠 EVENT_BUBBLE 一路冒到屏幕。
 * 只在屏幕的直接子对象上挂回调是不够的：主菜单的格子是 panel 的子对象，
 * 从格子上滑动时事件停在格子上，屏幕永远收不到，手势就被忽略，
 * 抬手时 LVGL 补发 CLICKED → 点进那个 app。 */
void bubble_events(lv_obj_t* obj) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
    uint32_t n = lv_obj_get_child_cnt(obj);
    for (uint32_t i = 0; i < n; i++) bubble_events(lv_obj_get_child(obj, i));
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
    App* a = depth_ ? stack_[depth_ - 1] : nullptr;
    return (a && a->name()) ? a->name() : "-";
}

/* 栈操作唯一入口：查表 → 注入上下文 → 建界面 → 挂手势。
 * 所有"进入某个 App"的路径都收敛到这里，避免 push/start 各写一遍注入逻辑。 */
void AppManager::enter(AppId id) {
    const AppEntry* e = catalog_find(id);
    if (!e || !e->factory) {
        hal::log::error("NAV", "unknown app id=%u", static_cast<unsigned>(id));
        return;
    }
    App* app = &e->factory();

    app->set_context(&ctx_);
    stack_[depth_++] = app;
    lv_obj_clean(lv_scr_act());
    app->onEnter();
    enableSwipeBack();
    hal::log::info("NAV", "enter %s, depth=%d", current_name(), depth_);
}

void AppManager::start(AppId home) {
    depth_ = 0;
    enter(home);
    /* 主菜单也要装手势钩子：不装的话，从某个格子上横向滑一下，
     * LVGL 识别出手势却没人处理，抬手时照样给格子补一次 CLICKED ——
     * 表现为「在主菜单滑一下就莫名其妙进了某个 app」。
     * enter() 里已经调过 enableSwipeBack()，这里不再重复。 */
}

void AppManager::push(AppId id) {
    if (depth_ >= kMaxDepth) {   // 栈满：静默忽略，不覆盖栈底
        hal::log::warn("NAV", "stack full (%d), drop id=%u", kMaxDepth, static_cast<unsigned>(id));
        return;
    }
    if (depth_) stack_[depth_ - 1]->onExit();   // 暂停前一个（界面随 clean 消失）
    enter(id);
}

void AppManager::enableSwipeBack() {
    /* 手势事件发给「按下时命中的那个叶子控件」，靠 EVENT_BUBBLE 一路冒泡到屏幕，
     * 屏幕上的 gesture_cb 才收得到。原版是把 handler 直接绑在各个控件上，
     * 这里改成统一冒泡，避免每加一个控件就要记得挂一次回调。 */
    lv_obj_t* scr = lv_scr_act();

    /* 屏幕级回调只挂一次 —— lv_scr_act() 是持久对象，lv_obj_clean() 不会销毁它。
     * 之前每次 push 都重复挂，进出 N 次后一次滑动会连续 pop N 层。 */
    if (!swipeBound_) {
        lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, nullptr);
        lv_obj_add_event_cb(scr, press_cb, LV_EVENT_PRESSED, nullptr);
        lv_obj_add_event_cb(scr, pressing_cb, LV_EVENT_PRESSING, nullptr);
        lv_obj_add_event_cb(scr, longPressBack_cb, EXLINK_EVENT_BACK_LONGPRESS, nullptr);
        swipeBound_ = true;
    }

    /* 子对象是 lv_obj_clean() 后新建的，每次 push 都要重新处理：
     * 让它们的事件都能冒泡到屏幕，屏幕上的回调才收得到。 */
    uint32_t n = lv_obj_get_child_cnt(scr);
    for (uint32_t i = 0; i < n; i++) bubble_events(lv_obj_get_child(scr, i));
}

void AppManager::press_cb(lv_event_t*) {
    lv_indev_t* indev = lv_indev_get_act();
    if (indev) lv_indev_get_point(indev, &instance().pressPt_);
}

void AppManager::pressing_cb(lv_event_t*) {
    /* 手指按住后移动超过阈值，就当作"拖动"，把这次触摸整个吞掉。
     *
     * 为什么需要：界面里没有任何可滚动对象（主菜单一屏铺满、面板与屏幕都不
     * 滚），LVGL 8 的 indev_proc_release() 只在「这次触摸滚动过某个对象」时
     * 才不发 CLICKED。既然没有对象可滚，手指在格子上滑一段再松手，LVGL 照样
     * 补发 CLICKED —— 用户只是想蹭一下菜单，结果直接进了某个 App。
     * 阈值取 12px：小于它的抖动仍算点击，手指正常点击的位移在 3px 内。 */
    lv_indev_t* indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    int32_t dx = p.x - instance().pressPt_.x;
    int32_t dy = p.y - instance().pressPt_.y;
    if (dx * dx + dy * dy <= kTapSlopPx * kTapSlopPx) return;

    /* 横向为主的拖动留给手势回调：向右滑 = 返回（gesture_cb 自己会 wait_release），
     * 在这里先吞掉的话手势根本不会被识别，返回就失效了。
     * 只有纵向拖动才在这里吞 —— 本工程没有可滚动列表，纵向拖动没有任何语义。 */
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    if (dy > dx) lv_indev_wait_release(indev);
}

void AppManager::longPressBack_cb(lv_event_t*) {
    /* 长按 PUSH 键返回（原固件 longpress_event_handler_back 行为）。
     *
     * 这个回调只挂在 EXLINK_EVENT_BACK_LONGPRESS 上，而该事件只由按键扫描
     * 代码发送，触摸屏永远不会触发到这里 —— 所以不需要再判断输入设备类型。 */
    if (!instance().at_home()) instance().pop();
}

void AppManager::gesture_cb(lv_event_t* e) {
    lv_indev_t* indev = lv_indev_get_act();
    if (!indev) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir != LV_DIR_RIGHT) return;

    /* 一旦识别为滑动手势，就吃掉这次触摸序列。
     *
     * 必须调：LVGL 8 的 indev_proc_release() 只用 scroll_obj 判断要不要发 CLICKED，
     * 完全不看 gesture_sent。若不 wait_release，手势抬手时 LVGL 仍会给按下对象
     * 补发一次 LV_EVENT_CLICKED —— 用户从某个按钮/格子上横向滑一下，
     * 松手就「顺手点进」那个 app。主菜单尤其明显（整屏都是格子）。
     * wait_release 会把这次按下-抬起整个吞掉，只留手势语义。 */
    lv_indev_wait_release(indev);

    if (!instance().at_home()) instance().pop();
    (void)e;
}

void AppManager::pop() {
    if (depth_ <= 1) return; // 栈底主菜单不可弹出

    /* 先让当前输入设备「等到松手」再继续。
     * 否则：长按/滑动触发 pop 时手指还按在屏幕上，
     * 松手产生的 RELEASED/CLICKED 会派发给刚重建的主菜单 ——
     * 用户看到的就是「界面退出去又自己进来」。
     * 这一句是这套返回逻辑的关键，不是可有可无的保险。 */
    lv_indev_t* indev = lv_indev_get_act();
    if (indev) lv_indev_wait_release(indev);

    stack_[depth_ - 1]->onExit();
    stack_[depth_ - 1] = nullptr;
    depth_--;
    lv_obj_clean(lv_scr_act());
    stack_[depth_ - 1]->onEnter();
    /* 恢复出来的界面同样是新建的控件，必须重新挂手势头。
     * 漏了这一步，pop 回主菜单后整屏格子都没有 EVENT_BUBBLE，
     * 手势冒不到屏幕 → 抬手补发 CLICKED → 又点进一个 app。 */
    enableSwipeBack();
    hal::log::info("NAV", "back to %s, depth=%d", current_name(), depth_);
}

void AppManager::loop(uint32_t now_ms) {
    if (depth_) stack_[depth_ - 1]->onLoop(now_ms);
    for (int i = 0; i < serviceCount_; i++) services_[i]->tick(now_ms);
}

/* ---- AppContext::nav 的三个回调 ----
 * App 侧只拿到这三个函数指针，看不到 AppManager 类型，所以这里必须是静态函数、
 * 由 self 参数带回实例。 */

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
