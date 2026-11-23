/**
 * 主菜单（Home App）—— 3 列网格 + 纵向滑动
 *
 * 屏幕 320x240。3 列网格，四周留足安全边距，
 * 规避 ST7789 面板左右边缘 1~5px 不可见的问题。
 *
 * 布局参数：
 *   格子   size=88x76
 *   panel  pos=(20,4)  宽 280
 *   列 x = col*92      ->  20, 112, 204  (右边界 292，右边距 28px)
 *   行 y = 4 + row*78  ->  4, 82, 160    (第4行滑动可见)
 *   左边距 20px / 右边距 28px，图标完整不贴屏幕边缘。
 */
#include "home_app.h"
#include <Arduino.h>
#include <stdio.h>
#include "../app_manager.h"
#include "pinmap_app.h"
#include "power_app.h"
#include "tool_apps.h"
#include "hal/display.h"
#include "ui/ui_common.h"
#include "ui.h"

namespace {

struct MenuItem {
    const char* label;
    const lv_img_dsc_t* icon;
};

MenuItem kMenu[] = {
    {"Pin Map",    &pinmap_png},
    {"DC POWER",   &power_png},
    {"PWM OUT",    &pwm_png},
    {"UART",       &usarthelper_png},
    {"I2C SCAN",   &i2c_png},
    {"Voltmeter",  &voltmeter_png},
    {"Simple DSO", &DSO_png},
    {"BLE UART",   &wireless_png},
    {"FRE Count",  &FREcounter_png},
    {"Device",     &readme_png},
};

App* kTargets[] = {
    &pinmap_app(), &power_app(), &pwm_app(), &uart_app(), &i2c_app(),
    &power_app(),   // Voltmeter 复用功率界面
    &dso_app(), &wireless_app(), &freq_app(), &pinmap_app(), // Device INFO
};
static_assert(sizeof(kTargets) / sizeof(kTargets[0]) == 10, "menu/target mismatch");

// ---- 3 列布局参数 ----
constexpr int COLS     = 3;
constexpr int CELL_W   = 88;
constexpr int CELL_H   = 76;
constexpr int COL_STEP = 92;   // 列间距：88 宽 + 4 间隙
constexpr int ROW_STEP = 78;   // 行间距
constexpr int PANEL_X  = 20;   // 左边距 20px（关键：避开面板左边缘）
constexpr int PANEL_Y  = 4;
constexpr int PANEL_W  = 280;  // 20 + 280 = 300，右边距 20px+
constexpr int PANEL_H  = 236;

class HomeApp : public App {
public:
    const char* name() const override { return "HOME"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);
        lv_obj_set_style_pad_all(lv_scr_act(), 0, 0);

        initStyles();

        // 可滚动容器：高度固定 = 屏幕高，内容超出后 LVGL 自动产生滚动
        panel_ = lv_obj_create(lv_scr_act());
        lv_obj_remove_style_all(panel_);
        lv_obj_set_size(panel_, PANEL_W, PANEL_H);
        lv_obj_set_pos(panel_, PANEL_X, PANEL_Y);
        lv_obj_set_style_bg_opa(panel_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_pad_all(panel_, 0, 0);
        lv_obj_set_style_border_width(panel_, 0, 0);
        lv_obj_set_style_radius(panel_, 0, 0);
        // 保留 LV_OBJ_FLAG_SCROLLABLE（lv_obj_create 默认就有），内容超出后自动滚动
        lv_obj_add_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(panel_, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(panel_, LV_SCROLLBAR_MODE_OFF);
        lv_obj_add_style(panel_, &s_panel_, 0);

        buildGrid();
        buildGroup();
    }

    void onExit() override {
        if (group_) { lv_group_del(group_); group_ = nullptr; }
    }

    void onLoop() override {
        // 静态网格，无需每帧刷新
    }

public:
    static HomeApp& instance() { static HomeApp app; return app; }

private:
    static void initStyles() {
        lv_style_init(&s_panel_);
        lv_style_set_bg_opa(&s_panel_, LV_OPA_TRANSP);
        lv_style_set_border_width(&s_panel_, 0);
        lv_style_set_pad_all(&s_panel_, 0);

        // ===== 蓝色科技风 =====
        // 关键：格子背景用纯黑 0x000000，与图标黑底完全一致，
        // 这样图标的黑色方块就不会与格子底色产生色差而显出方框。
        lv_style_init(&s_cell_);
        lv_style_set_bg_color(&s_cell_, lv_color_hex(0x000000));
        lv_style_set_bg_opa(&s_cell_, LV_OPA_COVER);
        lv_style_set_border_color(&s_cell_, lv_color_hex(0x1E3A8A)); // 深蓝边
        lv_style_set_border_width(&s_cell_, 2);
        lv_style_set_radius(&s_cell_, 10);
        lv_style_set_pad_all(&s_cell_, 0);
        lv_style_set_outline_width(&s_cell_, 0);
        lv_style_set_shadow_width(&s_cell_, 0);

        lv_style_init(&s_cell_press_);
        lv_style_set_bg_color(&s_cell_press_, lv_color_hex(0x0A1840));
        lv_style_set_border_color(&s_cell_press_, lv_color_hex(0x3B82F6));

        lv_style_init(&s_cell_focus_);
        lv_style_set_border_color(&s_cell_focus_, lv_color_hex(0x60A5FA)); // 亮蓝描边
        lv_style_set_border_width(&s_cell_focus_, 3);
        lv_style_set_bg_color(&s_cell_focus_, lv_color_hex(0x000000)); // 保持纯黑，不破坏图标融合

        lv_style_init(&s_label_);
        lv_style_set_text_color(&s_label_, lv_color_hex(0xD0E8FF)); // 淡蓝白
    }

    void buildGrid() {
        for (int i = 0; i < 10; i++) {
            int col = i % COLS;
            int row = i / COLS;

            lv_obj_t* cell = lv_obj_create(panel_);
            lv_obj_remove_style_all(cell);
            lv_obj_add_style(cell, &s_cell_, 0);
            lv_obj_add_style(cell, &s_cell_press_, LV_STATE_PRESSED);
            lv_obj_add_style(cell, &s_cell_focus_, LV_STATE_FOCUSED);
            lv_obj_set_size(cell, CELL_W, CELL_H);
            lv_obj_set_pos(cell, col * COL_STEP, row * ROW_STEP);
            lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(cell, click_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

            // 格子 96x78，边框 2px、padding 0 → 内容区 92x74。
            // 图标缩到 49x49（zoom 只改绘制，尺寸要另外设），标签 92x15：
            //   图标 y=4  → 底边 53
            //   标签 y=55 → 顶边 55
            // 两者留 2px 间隙，不重叠；标签底部 70 < 内容区高 74。
            // 一律用 set_pos 绝对定位：一旦给对象设过 align，
            // LVGL 会把 x/y 当成 align 的偏移量，set_pos 的结果会被覆盖。
            constexpr int kIconSz = 49;
            constexpr int kIconY  = 4;
            constexpr int kLblY   = 55;

            lv_obj_t* icon = lv_img_create(cell);
            lv_img_set_src(icon, kMenu[i].icon);
            lv_img_set_zoom(icon, 208);  // 208/256 ≈ 0.81 → 60*0.81 ≈ 49
            lv_obj_set_size(icon, kIconSz, kIconSz);
            // 图案视觉重心略偏右，额外左移 4px（-12 而非 -4）才显正
            lv_obj_set_pos(icon, (CELL_W - 12 - kIconSz) / 2, kIconY);
            lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(icon, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t* lbl = lv_label_create(cell);
            lv_label_set_text(lbl, kMenu[i].label);
            lv_obj_add_style(lbl, &s_label_, 0);
            lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
            lv_obj_set_size(lbl, CELL_W - 4, 15);
            lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_pos(lbl, 0, kLblY);
            lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);

            cells_[i] = cell;
        }
    }

    void buildGroup() {
        group_ = lv_group_create();
        lv_group_set_wrap(group_, true);
        for (int i = 0; i < 10; i++) lv_group_add_obj(group_, cells_[i]);
        if (hal::display::keypad_indev) {
            lv_indev_set_group(hal::display::keypad_indev, group_);
        }
    }

    static void click_cb(lv_event_t* e) {
        int idx = (int)(intptr_t)lv_event_get_user_data(e);
        if (idx >= 0 && idx < 10) AppManager::instance().push(*kTargets[idx]);
    }

    lv_obj_t* panel_ = nullptr;
    lv_obj_t* cells_[10] = {};
    lv_group_t* group_ = nullptr;

    inline static lv_style_t s_panel_{};
    inline static lv_style_t s_cell_{};
    inline static lv_style_t s_cell_press_{};
    inline static lv_style_t s_cell_focus_{};
    inline static lv_style_t s_label_{};
};

} // namespace

App& home_app() {
    static HomeApp app;
    return app;
}
