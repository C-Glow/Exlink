/**
 * @file home_app.cpp
 * @brief 主菜单 App：4 列网格一屏铺满，不滚动。
 *
 * 几何参数统一定义在 domain::menu_model，由 App 与 host 布局测试共用。
 * 禁用滚动是因为拖动会触发整个面板重绘，40MHz SPI 下单帧约 26ms。
 */
#include "home_app.h"

#include <Arduino.h>
#include <stdio.h>

#include "app/app_context.h"
#include "app/catalog.h"
#include "domain/menu_model.h"
#include "hal/display.h"

namespace {

class HomeApp : public App {
public:
    const char* name() const override { return "HOME"; }

    void set_context(const AppContext* ctx) override { ctx_ = ctx; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);
        lv_obj_set_style_pad_all(lv_scr_act(), 0, 0);

        initStyles();

        // lv_obj_create 默认带 SCROLLABLE，必须显式清掉，否则滑动面板会触发整块重绘掉帧。
        panel_ = lv_obj_create(lv_scr_act());
        lv_obj_remove_style_all(panel_);
        lv_obj_set_size(panel_, domain::kMenuPanelW, domain::kMenuPanelH);
        lv_obj_set_pos(panel_, domain::kMenuPanelX, domain::kMenuPanelY);
        lv_obj_set_style_bg_opa(panel_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_pad_all(panel_, 0, 0);
        lv_obj_set_style_border_width(panel_, 0, 0);
        lv_obj_set_style_radius(panel_, 0, 0);
        lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_style(panel_, &s_panel_, 0);

        buildGrid();
        buildGroup();
    }

    void onExit() override {
        if (group_) { lv_group_del(group_); group_ = nullptr; }
    }

    void onLoop(uint32_t now_ms) override {
        (void)now_ms;   // 静态网格，无需每帧刷新
    }

public:
    static HomeApp& instance() { static HomeApp app; return app; }

private:
    static void initStyles() {
        lv_style_init(&s_panel_);
        lv_style_set_bg_opa(&s_panel_, LV_OPA_TRANSP);
        lv_style_set_border_width(&s_panel_, 0);
        lv_style_set_pad_all(&s_panel_, 0);

        // 格子背景用纯黑与图标黑底一致，避免图标显出方框。
        lv_style_init(&s_cell_);
        lv_style_set_bg_color(&s_cell_, lv_color_hex(0x000000));
        lv_style_set_bg_opa(&s_cell_, LV_OPA_COVER);
        lv_style_set_border_color(&s_cell_, lv_color_hex(0x1E3A8A));
        lv_style_set_border_width(&s_cell_, 2);
        lv_style_set_radius(&s_cell_, 10);
        lv_style_set_pad_all(&s_cell_, 0);
        lv_style_set_outline_width(&s_cell_, 0);
        lv_style_set_shadow_width(&s_cell_, 0);

        lv_style_init(&s_cell_press_);
        lv_style_set_bg_color(&s_cell_press_, lv_color_hex(0x0A1840));
        lv_style_set_border_color(&s_cell_press_, lv_color_hex(0x3B82F6));

        lv_style_init(&s_cell_focus_);
        lv_style_set_border_color(&s_cell_focus_, lv_color_hex(0x60A5FA));
        lv_style_set_border_width(&s_cell_focus_, 3);
        lv_style_set_bg_color(&s_cell_focus_, lv_color_hex(0x000000)); // 保持纯黑，不破坏图标融合

        lv_style_init(&s_label_);
        lv_style_set_text_color(&s_label_, lv_color_hex(0xD0E8FF));
    }

    void buildGrid() {
        const MenuEntry* items = catalog_menu_items(&menuCount_);
        for (int i = 0; i < menuCount_; i++) {
            // menu_cell_rect() 返回屏幕绝对坐标，格子是 panel_ 子对象，需减去面板原点。
            const domain::CellRect r = domain::menu_cell_rect(i);

            lv_obj_t* cell = lv_obj_create(panel_);
            lv_obj_remove_style_all(cell);
            lv_obj_add_style(cell, &s_cell_, 0);
            lv_obj_add_style(cell, &s_cell_press_, LV_STATE_PRESSED);
            lv_obj_add_style(cell, &s_cell_focus_, LV_STATE_FOCUSED);
            lv_obj_set_size(cell, r.w, r.h);
            lv_obj_set_pos(cell, r.x - domain::kMenuPanelX, r.y - domain::kMenuPanelY);
            lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(cell, click_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

            // 格子内容区 62x72：图标 44x44 (y=3)，标签 y=56，二者不重叠且不溢出。
            // 一律用 set_pos 定位：设过 align 后 LVGL 会把 x/y 当作对齐偏移量。
            constexpr int kIconSz = 44;
            constexpr int kIconY  = 3;
            constexpr int kLblY   = 56;

            lv_obj_t* icon = lv_img_create(cell);
            if (items[i].icon) lv_img_set_src(icon, (const lv_img_dsc_t*)items[i].icon);
            lv_img_set_zoom(icon, 188);  // 188/256 ≈ 0.73 → 60*0.73 ≈ 44
            lv_obj_set_size(icon, kIconSz, kIconSz);
            // 图标 PNG 的图案相对画布偏右约 8px（按 zoom 188 折算后），水平补 -8px 拉回中线。
            lv_obj_set_pos(icon, (r.w - 4 - kIconSz) / 2 - 8, kIconY);
            lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(icon, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t* lbl = lv_label_create(cell);
            lv_label_set_text(lbl, items[i].label ? items[i].label : "");
            lv_obj_add_style(lbl, &s_label_, 0);
            // 4 列时内容区仅 62px 宽，10px 字号避免标签换行并溢出格子。
            lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, 0);
            lv_obj_set_size(lbl, r.w - 4, 13);
            lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
            lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_pos(lbl, 0, kLblY);
            lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);

            cells_[i] = cell;
        }
    }

    void buildGroup() {
        group_ = lv_group_create();
        lv_group_set_wrap(group_, true);
        for (int i = 0; i < menuCount_; i++) lv_group_add_obj(group_, cells_[i]);
        if (hal::display::keypad_indev) {
            lv_indev_set_group(hal::display::keypad_indev, group_);
        }
    }

    // 回调只拿到下标，目标 AppId 由 catalog 决定；ctx_ 由框架在 onEnter 前注入。
    static void click_cb(lv_event_t* e) {
        HomeApp& self = instance();
        int idx = (int)(intptr_t)lv_event_get_user_data(e);
        if (idx < 0 || idx >= self.menuCount_ || !self.ctx_ || !self.ctx_->nav.push) return;
        int n = 0;
        const MenuEntry* items = catalog_menu_items(&n);
        if (idx >= n) return;
        self.ctx_->nav.push((uint8_t)items[idx].target, self.ctx_->self);
    }

    lv_obj_t* panel_ = nullptr;
    static constexpr int kMaxCells = 12;   // 菜单上限：9 个 App + 2 个别名 + 余量
    lv_obj_t* cells_[kMaxCells] = {};
    int menuCount_ = 0;
    lv_group_t* group_ = nullptr;
    const AppContext* ctx_ = nullptr;

    inline static lv_style_t s_panel_{};
    inline static lv_style_t s_cell_{};
    inline static lv_style_t s_cell_press_{};
    inline static lv_style_t s_cell_focus_{};
    inline static lv_style_t s_label_{};
};

} // namespace

App& home_app() { return HomeApp::instance(); }
