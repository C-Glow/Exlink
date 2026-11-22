#include "home_app.h"
#include <Arduino.h>
#include <stdio.h>
#include "../app_manager.h"
#include "pinmap_app.h"
#include "power_app.h"
#include "tool_apps.h"
#include "hal/display.h"
#include "ui/ui_common.h"
#include "ui.h" // 图片资源声明（main_png.c 定义，C 链接）

// ---- 菜单项静态数据 ----
namespace {
struct MenuItem {
    const char* label;
    const lv_img_dsc_t* icon;
    lv_font_t const* font;
};

// 10 个图标（main_png.c 导出，声明见 ui.h）

MenuItem kMenu[] = {
    {"Pin Map",      &pinmap_png,      &lv_font_montserrat_20},
    {"DC POWER",     &power_png,       &lv_font_montserrat_20},
    {"PWM OUT",      &pwm_png,         &lv_font_montserrat_20},
    {"UART HELPER",  &usarthelper_png, &lv_font_montserrat_16},
    {"I2C SCAN",     &i2c_png,         &lv_font_montserrat_20},
    {"Voltmeter",    &voltmeter_png,   &lv_font_montserrat_20},
    {"Simple DSO",   &DSO_png,         &lv_font_montserrat_20},
    {"BLE UART",     &wireless_png,    &lv_font_montserrat_20},
    {"FRE Count",    &FREcounter_png,  &lv_font_montserrat_20},
    {"Device INFO",  &readme_png,      &lv_font_montserrat_20},
};

App* kTargets[] = {
    &pinmap_app(), &power_app(), &pwm_app(), &uart_app(), &i2c_app(),
    &power_app(), // Voltmeter 复用功率界面（原 btn6 -> voltmeter_init）
    &dso_app(), &wireless_app(), &freq_app(), &pinmap_app(), // Device INFO 暂用 pinmap（原 readme_init）
};
static_assert(sizeof(kTargets) / sizeof(kTargets[0]) == 10, "menu/target mismatch");

constexpr int LINE_X1 = 60, LINE_Y1 = 45, LINE_X2 = 60, LINE_Y2 = 115;

class HomeApp : public App {
public:
    const char* name() const override { return "HOME"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        // 左侧装饰线与 Logo（原 ui_Image1/2 + line 动画）
        lv_obj_t* line = lv_line_create(lv_scr_act());
        static lv_point_t points[] = {{LINE_X1, LINE_Y1}, {LINE_X2, LINE_Y2}};
        lv_line_set_points(line, points, 2);
        lv_obj_set_style_line_width(line, 10, 0);
        lv_obj_set_style_line_color(line, lv_color_hex(0xFF0000), 0);
        lv_obj_set_style_line_rounded(line, true, LV_PART_MAIN);

        lv_obj_t* logo = lv_img_create(lv_scr_act());
        lv_img_set_src(logo, &Exlink_png);
        lv_obj_set_pos(logo, 55, 150);

        // 菜单面板（原 panel + btn1..btn10）
        panel_ = lv_obj_create(lv_scr_act());
        lv_obj_set_size(panel_, 230, 240);
        lv_obj_set_pos(panel_, 10, 0);
        lv_obj_set_style_bg_color(panel_, lv_color_hex(0x000000), 0);
        lv_obj_set_style_border_width(panel_, 0, 0);
        lv_obj_remove_style(panel_, 0, LV_PART_SCROLLBAR);
        lv_obj_set_flex_flow(panel_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scroll_dir(panel_, LV_DIR_VER);

        static lv_style_t borderStyle; // 红 3px 圆角（原 style_rect）
        lv_style_init(&borderStyle);
        lv_style_set_border_color(&borderStyle, lv_color_hex(0xFF0000));
        lv_style_set_border_width(&borderStyle, 3);
        lv_style_set_bg_color(&borderStyle, lv_color_hex(0x000000));
        lv_style_set_radius(&borderStyle, 20);

        static lv_style_t focusStyle; // 金色聚焦边框
        lv_style_init(&focusStyle);
        lv_style_set_border_color(&focusStyle, lv_color_hex(0xFFD700));
        lv_style_set_border_width(&focusStyle, 5);

        for (int i = 0; i < 10; i++) {
            lv_obj_t* btn = lv_btn_create(panel_);
            lv_obj_set_size(btn, 215, 80);
            lv_obj_add_style(btn, &borderStyle, 0);
            lv_obj_add_style(btn, &focusStyle, LV_STATE_FOCUSED);
            lv_obj_add_event_cb(btn, menuClick_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

            lv_obj_t* lbl = lv_label_create(btn);
            lv_obj_align(lbl, LV_ALIGN_OUT_RIGHT_MID, 0, 18);
            lv_label_set_text(lbl, kMenu[i].label);
            lv_obj_set_style_text_font(lbl, kMenu[i].font, 0);

            lv_obj_t* img = lv_img_create(btn);
            lv_img_set_src(img, kMenu[i].icon);
            lv_obj_set_size(img, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_align(img, LV_ALIGN_OUT_RIGHT_MID, 126, 0);

            buttons_[i] = btn;
        }

        // 右侧滑条选择器（原 slider + update_slider_timer）
        slider_ = lv_slider_create(lv_scr_act());
        lv_obj_set_size(slider_, 15, 90);
        lv_obj_set_pos(slider_, 260, 30);
        lv_slider_set_range(slider_, 1, 10);
        lv_slider_set_value(slider_, 10, LV_ANIM_OFF);
        lv_obj_set_style_bg_opa(slider_, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(slider_, lv_color_hex(0xFF0000), LV_PART_KNOB);
        lv_obj_set_style_bg_color(slider_, lv_color_hex(0x333333), LV_PART_MAIN);
        lv_obj_set_style_bg_color(slider_, lv_color_hex(0x333333), LV_PART_INDICATOR);
        lv_obj_add_event_cb(slider_, slider_cb, LV_EVENT_ALL, NULL);
        sliderTimer_ = lv_timer_create(sliderTick_cb, 300, this);

        lv_obj_update_snap(panel_, LV_ANIM_OFF);

        // 电池/状态标签
        batLabel_ = lv_label_create(lv_scr_act());
        lv_label_set_text(batLabel_, " ");
        lv_obj_set_pos(batLabel_, 251, 196);
        lv_obj_set_style_text_color(batLabel_, lv_color_hex(0x32CD32), 0);
        lv_obj_set_style_text_font(batLabel_, &lv_font_montserrat_26, 0);

        // 键盘导航组
        group_ = lv_group_create();
        lv_indev_set_group(hal::display::keypad_indev, group_);
        for (int i = 0; i < 10; i++) lv_group_add_obj(group_, buttons_[i]);
    }

    void onExit() override {
        if (sliderTimer_) { lv_timer_del(sliderTimer_); sliderTimer_ = nullptr; }
        if (group_) { lv_group_del(group_); group_ = nullptr; }
    }

    void onLoop() override {
        // 滑条跟随焦点（原 update_slider_timer 逻辑，移到 onLoop 免定时器）
        for (int i = 0; i < 10; i++) {
            if (lv_obj_has_state(buttons_[i], LV_STATE_FOCUSED)) {
                lv_slider_set_value(slider_, 10 - i, LV_ANIM_OFF);
            }
        }
    }

public:
    static HomeApp& instance() { static HomeApp app; return app; }

private:
    static void menuClick_cb(lv_event_t* e) {
        int idx = (int)(intptr_t)lv_event_get_user_data(e);
        AppManager::instance().push(*kTargets[idx]);
    }

    static void slider_cb(lv_event_t* e) {
        lv_obj_t* slider = lv_event_get_target(e);
        int value = lv_slider_get_value(slider);
        int idx = 10 - value; // value 1..10 → btn10..btn1
        if (idx >= 0 && idx < 10) {
            lv_group_focus_obj(instance().buttons_[idx]);
        }
    }

    static void sliderTick_cb(lv_timer_t* timer) {
        (void)timer; // 焦点跟随已移入 onLoop，保留定时器占位以兼容原节奏
    }

    lv_obj_t* panel_ = nullptr;
    lv_obj_t* buttons_[10] = {};
    lv_obj_t* slider_ = nullptr;
    lv_obj_t* batLabel_ = nullptr;
    lv_timer_t* sliderTimer_ = nullptr;
    lv_group_t* group_ = nullptr;
};

} // namespace

App& home_app() {
    static HomeApp app;
    return app;
}
