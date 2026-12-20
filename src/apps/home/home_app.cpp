/**
 * @file home_app.cpp
 * @brief 主菜单 App：支持 4 列网格与单列纵向列表两种桌面布局。
 *
 * 几何参数统一定义在 domain::menu_model，由 App 与 host 布局测试共用。
 * 网格模式内容固定一屏，列表模式按设置开启纵向滚动。
 */
#include "home_app.h"

#include <Arduino.h>
#include <new>
#include <stdio.h>

#include "app/app_context.h"
#include "app/catalog.h"
#include "domain/menu_model.h"
#include "hal/display.h"
#include "services/settings.h"
#include "ui/ui.h"

namespace {

class HomeApp : public App {
public:
    const char* name() const override { return "HOME"; }

    void set_context(const AppContext* ctx) override { ctx_ = ctx; }

    void onEnter() override {
        ui::apply_screen(lv_scr_act());
        lv_obj_set_style_pad_all(lv_scr_act(), 0, 0);

        initStyles();

        const bool list = services::settings().home_layout() == domain::HomeLayout::List;
        listMode_ = list;
        panelX_ = list ? domain::kMenuListPanelX : domain::kMenuPanelX;
        panelY_ = list ? domain::kMenuListPanelY : domain::kMenuPanelY;

        // lv_obj_create 默认带 SCROLLABLE，先显式清掉；仅列表模式下方按需重新开启。
        panel_ = lv_obj_create(lv_scr_act());
        lv_obj_remove_style_all(panel_);
        lv_obj_set_size(panel_, list ? domain::kMenuListPanelW : domain::kMenuPanelW,
                        list ? domain::kMenuListPanelH : domain::kMenuPanelH);
        lv_obj_set_pos(panel_, panelX_, panelY_);
        lv_obj_set_style_bg_opa(panel_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_pad_all(panel_, 0, 0);
        lv_obj_set_style_border_width(panel_, 0, 0);
        lv_obj_set_style_radius(panel_, 0, 0);
        lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_style(panel_, &s_panel_, 0);

        if (list) {
            // 列表需要触摸纵向滚动；滚动条常显在右侧留白区，提示还有更多内容。
            lv_obj_add_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_scroll_dir(panel_, LV_DIR_VER);
            lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLL_ELASTIC);
            // 松手即停，避免惯性滚动持续触发整屏重绘。
            lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLL_MOMENTUM);
            lv_obj_set_scrollbar_mode(panel_, LV_SCROLLBAR_MODE_ON);
            lv_obj_set_style_bg_color(panel_, lv_color_hex(ui::color::kAxis), LV_PART_SCROLLBAR);
            lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, LV_PART_SCROLLBAR);
            lv_obj_set_style_width(panel_, 4, LV_PART_SCROLLBAR);
            lv_obj_set_style_radius(panel_, 2, LV_PART_SCROLLBAR);
            lv_obj_set_style_pad_right(panel_, 5, LV_PART_SCROLLBAR);
            lv_obj_set_style_pad_top(panel_, 10, LV_PART_SCROLLBAR);
            lv_obj_set_style_pad_bottom(panel_, 10, LV_PART_SCROLLBAR);
        }

        const MenuEntry* items = catalog_menu_items(&menuCount_);
        if (list) buildList(items);
        else buildGrid(items);
        buildGroup();
    }

    void onExit() override {
        if (group_) { lv_group_del(group_); group_ = nullptr; }
    }

    void onLoop(uint32_t now_ms) override {
        (void)now_ms;   // 静态桌面，无需每帧刷新
    }

private:
    static void initStyles() {
        // 静态样式只需初始化一次；lv_style_init 不会释放旧的属性数组，重复初始化会泄漏堆。
        static bool inited = false;
        if (inited) return;
        inited = true;

        lv_style_init(&s_panel_);
        lv_style_set_bg_opa(&s_panel_, LV_OPA_TRANSP);
        lv_style_set_border_width(&s_panel_, 0);
        lv_style_set_pad_all(&s_panel_, 0);

        // 格子背景用纯黑与图标黑底一致，避免图标显出方框。
        lv_style_init(&s_cell_);
        lv_style_set_bg_color(&s_cell_, lv_color_hex(ui::color::kBg));
        lv_style_set_bg_opa(&s_cell_, LV_OPA_COVER);
        lv_style_set_border_color(&s_cell_, lv_color_hex(ui::color::kBorder));
        lv_style_set_border_width(&s_cell_, 2);
        lv_style_set_radius(&s_cell_, 10);
        lv_style_set_pad_all(&s_cell_, 0);
        lv_style_set_outline_width(&s_cell_, 0);
        lv_style_set_shadow_width(&s_cell_, 0);

        lv_style_init(&s_cell_press_);
        lv_style_set_bg_color(&s_cell_press_, lv_color_hex(0x0C1E33));
        lv_style_set_border_color(&s_cell_press_, lv_color_hex(ui::color::kAccent));

        lv_style_init(&s_cell_focus_);
        lv_style_set_border_color(&s_cell_focus_, lv_color_hex(ui::color::kAccent));
        lv_style_set_border_width(&s_cell_focus_, 2);
        lv_style_set_bg_color(&s_cell_focus_, lv_color_hex(ui::color::kBg)); // 保持纯黑，不破坏图标融合

        lv_style_init(&s_label_);
        lv_style_set_text_color(&s_label_, lv_color_hex(ui::color::kText));

        // 列表行不铺底色，直接露出黑色屏幕底；滚动重绘时省去整行填充。
        lv_style_init(&s_list_cell_);
        // 图标是黑底位图，行卡片也用纯黑底，避免左栏露出一块黑色方框。
        lv_style_set_bg_color(&s_list_cell_, lv_color_hex(ui::color::kBg));
        lv_style_set_bg_opa(&s_list_cell_, LV_OPA_COVER);
        lv_style_set_border_color(&s_list_cell_, lv_color_hex(ui::color::kBorder));
        lv_style_set_border_width(&s_list_cell_, 2);
        lv_style_set_radius(&s_list_cell_, 14);
        lv_style_set_pad_all(&s_list_cell_, 0);
        lv_style_set_outline_width(&s_list_cell_, 0);
        lv_style_set_shadow_width(&s_list_cell_, 0);

        lv_style_init(&s_list_cell_press_);
        lv_style_set_border_color(&s_list_cell_press_, lv_color_hex(ui::color::kAccent));

        lv_style_init(&s_list_cell_focus_);
        lv_style_set_border_color(&s_list_cell_focus_, lv_color_hex(ui::color::kAccent));
    }

    lv_obj_t* makeCell(int idx, const domain::CellRect& r) {
        // menu_*_rect() 返回屏幕绝对坐标，格子是 panel_ 子对象，需减去面板原点。
        lv_obj_t* cell = lv_obj_create(panel_);
        lv_obj_remove_style_all(cell);
        lv_obj_add_style(cell, listMode_ ? &s_list_cell_ : &s_cell_, 0);
        lv_obj_add_style(cell, listMode_ ? &s_list_cell_press_ : &s_cell_press_, LV_STATE_PRESSED);
        lv_obj_add_style(cell, listMode_ ? &s_list_cell_focus_ : &s_cell_focus_, LV_STATE_FOCUSED);
        lv_obj_set_size(cell, r.w, r.h);
        lv_obj_set_pos(cell, r.x - panelX_, r.y - panelY_);
        lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
        cellCtx_[idx].self = this;
        cellCtx_[idx].idx = idx;
        lv_obj_add_event_cb(cell, click_cb, LV_EVENT_CLICKED, &cellCtx_[idx]);
        cells_[idx] = cell;
        return cell;
    }

    void buildGrid(const MenuEntry* items) {
        for (int i = 0; i < menuCount_; i++) {
            const domain::CellRect r = domain::menu_cell_rect(i);
            lv_obj_t* cell = makeCell(i, r);

            // 图标按 59px 原生尺寸绘制，占据上部内容区；标签紧随其后且不重叠。
            // 一律用 set_pos 定位：设过 align 后 LVGL 会把 x/y 当作对齐偏移量。
            constexpr int kIconSz = 59;
            constexpr int kIconY  = 0;
            constexpr int kLblY   = 59;

            lv_obj_t* icon = lv_img_create(cell);
            if (items[i].icon) lv_img_set_src(icon, (const lv_img_dsc_t*)items[i].icon);
            lv_obj_set_size(icon, kIconSz, kIconSz);
            // PNG 底图本身居中；等比例绘制且不再叠加手工偏移，避免不同图标错位。
            lv_obj_set_pos(icon, (r.w - 4 - kIconSz) / 2, kIconY);
            lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(icon, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t* lbl = lv_label_create(cell);
            lv_label_set_text(lbl, items[i].label ? items[i].label : "");
            lv_obj_add_style(lbl, &s_label_, 0);
            // 4 列时内容区仅 59px 宽，10px 字号避免标签换行并溢出格子。
            lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, 0);
            lv_obj_set_size(lbl, r.w - 4, 13);
            lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
            lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_pos(lbl, 0, kLblY);
            lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);
        }
    }

    void buildList(const MenuEntry* items) {
        for (int i = 0; i < menuCount_; i++) {
            const domain::CellRect r = domain::menu_list_row_rect(i);
            lv_obj_t* cell = makeCell(i, r);
            lv_obj_add_event_cb(cell, focus_cb, LV_EVENT_FOCUSED, nullptr);

            // 列表行：59px 图标原生尺寸绘制，与网格图标等大且无需缩放。
            // 子控件坐标以边框内沿为原点；边框恒为 2px，焦点切换时图标不会跟着位移。
            constexpr int kCellBorder = 2;
            constexpr int kIconSz = 59;
            constexpr int kIconX = 8;
            constexpr int kLabelX = 80;
            constexpr int kLabelH = 27;   // montserrat_22 行高
            constexpr int kArrowW = 18;
            constexpr int kArrowPad = 10;
            constexpr int kArrowGap = 8;
            constexpr int kArrowH = 24;
            const int innerW = r.w - 2 * kCellBorder;
            const int innerH = r.h - 2 * kCellBorder;

            lv_obj_t* icon = lv_img_create(cell);
            if (items[i].icon) lv_img_set_src(icon, (const lv_img_dsc_t*)items[i].icon);
            lv_obj_set_size(icon, kIconSz, kIconSz);
            lv_obj_set_pos(icon, kIconX, (innerH - kIconSz) / 2);
            lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(icon, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t* lbl = lv_label_create(cell);
            lv_label_set_text(lbl, items[i].label ? items[i].label : "");
            lv_obj_add_style(lbl, &s_label_, 0);
            lv_obj_set_style_text_font(lbl, &lv_font_montserrat_22, 0);
            lv_obj_set_size(lbl, innerW - kLabelX - kArrowW - kArrowPad - kArrowGap, kLabelH);
            lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
            lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_LEFT, 0);
            lv_obj_set_pos(lbl, kLabelX, (innerH - kLabelH) / 2);
            lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);

            lv_obj_t* arrow = lv_label_create(cell);
            lv_label_set_text(arrow, LV_SYMBOL_RIGHT);
            lv_obj_set_style_text_font(arrow, &lv_font_montserrat_18, 0);
            lv_obj_set_style_text_color(arrow, lv_color_hex(ui::color::kTextMuted), 0);
            lv_obj_set_size(arrow, kArrowW, kArrowH);
            lv_obj_set_style_text_align(arrow, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_pos(arrow, innerW - kArrowPad - kArrowW, (innerH - kArrowH) / 2);
            lv_obj_clear_flag(arrow, LV_OBJ_FLAG_CLICKABLE);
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
        auto* c = static_cast<CellCtx*>(lv_event_get_user_data(e));
        if (!c || !c->self) return;
        HomeApp* self = c->self;
        int idx = c->idx;
        if (idx < 0 || idx >= self->menuCount_ || !self->ctx_ || !self->ctx_->nav.push) return;
        int n = 0;
        const MenuEntry* items = catalog_menu_items(&n);
        if (idx >= n) return;
        self->ctx_->nav.push((uint8_t)items[idx].target, self->ctx_->self);
    }

    static void focus_cb(lv_event_t* e) {
        lv_obj_t* cell = lv_event_get_target(e);
        if (cell) lv_obj_scroll_to_view(cell, LV_ANIM_OFF);
    }

    lv_obj_t* panel_ = nullptr;
    static constexpr int kMaxCells = 12;   // 菜单上限：当前 10 个 App + 2 个别名
    // 格子回调需要“哪个实例 + 哪个下标”，单个 user_data 只能传结构体地址；数组成员地址稳定。
    struct CellCtx { HomeApp* self; int idx; };
    CellCtx cellCtx_[kMaxCells] = {};
    lv_obj_t* cells_[kMaxCells] = {};
    int menuCount_ = 0;
    bool listMode_ = false;
    int panelX_ = domain::kMenuPanelX;
    int panelY_ = domain::kMenuPanelY;
    lv_group_t* group_ = nullptr;
    const AppContext* ctx_ = nullptr;

    inline static lv_style_t s_panel_{};
    inline static lv_style_t s_cell_{};
    inline static lv_style_t s_cell_press_{};
    inline static lv_style_t s_cell_focus_{};
    inline static lv_style_t s_label_{};
    inline static lv_style_t s_list_cell_{};
    inline static lv_style_t s_list_cell_press_{};
    inline static lv_style_t s_list_cell_focus_{};
};

} // namespace

App* home_create() { return new HomeApp; }
