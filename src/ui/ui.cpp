#include "ui/ui.h"

namespace ui {

// 字号索引到 LVGL 字体的映射，未知字号回退到 16 号。
static const lv_font_t* font_of(int size) {
    switch (size) {
    case 10: return &lv_font_montserrat_10;
    case 12: return &lv_font_montserrat_12;
    case 14: return &lv_font_montserrat_14;
    case 18: return &lv_font_montserrat_18;
    case 20: return &lv_font_montserrat_20;
    default: return &lv_font_montserrat_16;
    }
}

lv_obj_t* build_top_bar(lv_obj_t* parent, const char* title, bool show_back, lv_event_cb_t back_cb) {
    lv_obj_t* bar = lv_obj_create(parent);
    lv_obj_remove_style(bar, 0, LV_PART_SCROLLBAR);
    lv_obj_set_size(bar, 320, 26);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x202020), 0);
    lv_obj_set_style_border_width(bar, 0, 0);

    if (show_back && back_cb) {
        lv_obj_t* back = lv_btn_create(bar);
        lv_obj_set_size(back, 34, 22);
        lv_obj_align(back, LV_ALIGN_LEFT_MID, 2, 0);
        lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_t* lbl = lv_label_create(back);
        lv_obj_center(lbl);
        lv_label_set_text(lbl, LV_SYMBOL_LEFT);
    }

    lv_obj_t* titleLbl = lv_label_create(bar);
    lv_obj_align(titleLbl, LV_ALIGN_LEFT_MID, show_back ? 42 : 6, 0);
    lv_label_set_text(titleLbl, title);
    lv_obj_set_style_text_color(titleLbl, lv_color_hex(0xFFD700), 0);
    lv_obj_set_style_text_font(titleLbl, &lv_font_montserrat_16, 0);
    return bar;
}

void pin_badge(lv_obj_t* parent, int x, int y, const PinBadge& badge) {
    pin_badge(parent, x, y, badge, kBadgeTall);
}

void pin_badge(lv_obj_t* parent, int x, int y, const PinBadge& badge, const BadgeSize& size) {
    lv_obj_t* rect = lv_obj_create(parent);
    lv_obj_remove_style(rect, 0, LV_PART_SCROLLBAR);
    lv_obj_set_size(rect, size.w, size.h);
    lv_obj_set_pos(rect, x, y);
    lv_obj_set_style_radius(rect, 5, LV_PART_MAIN);
    lv_obj_set_style_bg_color(rect, lv_color_hex(badge.color), LV_PART_MAIN);

    // lv_obj_create 默认带约 10px 内边距与 1px 边框，会使 35px 高徽章的内容区
    // 变成负数，导致 TOP_MID/BOTTOM_MID 对齐错位；清零后内容区等于徽章高度。
    lv_obj_set_style_pad_all(rect, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(rect, 0, LV_PART_MAIN);

    // 两行分别贴上/下沿，行高之和须小于徽章高度，否则会相互压住。
    if (badge.top && badge.top[0]) {
        lv_obj_t* topLbl = lv_label_create(rect);
        lv_label_set_text(topLbl, badge.top);
        lv_obj_set_style_text_font(topLbl, font_of(size.top_font), 0);
        lv_obj_align(topLbl, LV_ALIGN_TOP_MID, 0, size.top_pad);
    }

    if (badge.bottom && badge.bottom[0]) {
        lv_obj_t* botLbl = lv_label_create(rect);
        lv_label_set_text(botLbl, badge.bottom);
        lv_obj_set_style_text_font(botLbl, font_of(size.bottom_font), 0);
        lv_obj_align(botLbl, LV_ALIGN_BOTTOM_MID, 0, size.bottom_pad);
    }
}

void row_hint(lv_obj_t* parent, const char* text, int x, int y) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_pos(lbl, x, y);
    lv_label_set_recolor(lbl, true);
}

} // namespace ui
