#include "ui_common.h"

namespace ui_common {

lv_obj_t* buildTopBar(lv_obj_t* parent, const char* title, bool showBack, lv_event_cb_t backCb) {
    lv_obj_t* bar = lv_obj_create(parent);
    lv_obj_remove_style(bar, 0, LV_PART_SCROLLBAR);
    lv_obj_set_size(bar, 320, 26);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x202020), 0);
    lv_obj_set_style_border_width(bar, 0, 0);

    if (showBack && backCb) {
        lv_obj_t* back = lv_btn_create(bar);
        lv_obj_set_size(back, 34, 22);
        lv_obj_align(back, LV_ALIGN_LEFT_MID, 2, 0);
        lv_obj_add_event_cb(back, backCb, LV_EVENT_CLICKED, NULL);
        lv_obj_t* lbl = lv_label_create(back);
        lv_obj_center(lbl);
        lv_label_set_text(lbl, LV_SYMBOL_LEFT);
    }

    lv_obj_t* titleLbl = lv_label_create(bar);
    lv_obj_align(titleLbl, LV_ALIGN_LEFT_MID, showBack ? 42 : 6, 0);
    lv_label_set_text(titleLbl, title);
    lv_obj_set_style_text_color(titleLbl, lv_color_hex(0xFFD700), 0);
    lv_obj_set_style_text_font(titleLbl, &lv_font_montserrat_16, 0);
    return bar;
}

void pinBadge(lv_obj_t* parent, int x, int y, const PinBadge& badge) {
    lv_obj_t* rect = lv_obj_create(parent);
    lv_obj_remove_style(rect, 0, LV_PART_SCROLLBAR);
    lv_obj_set_size(rect, 21, 65);
    lv_obj_set_pos(rect, x, y);
    lv_obj_set_style_radius(rect, 5, LV_PART_MAIN);
    lv_obj_set_style_bg_color(rect, lv_color_hex(badge.color), LV_PART_MAIN);

    lv_obj_t* topLbl = lv_label_create(rect);
    lv_label_set_text(topLbl, badge.top);
    lv_obj_set_style_text_font(topLbl, &lv_font_montserrat_12, 0);
    lv_obj_align(topLbl, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t* numLbl = lv_label_create(rect);
    lv_label_set_text(numLbl, badge.number);
    lv_obj_set_style_text_font(numLbl, &lv_font_montserrat_16, 0);
    lv_obj_align(numLbl, LV_ALIGN_BOTTOM_MID, 0, 0);
}

void rowHint(lv_obj_t* parent, const char* text, int x, int y) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_pos(lbl, x, y);
    lv_label_set_recolor(lbl, true);
}

} // namespace ui_common
