#include "ui_common.h"

namespace ui_common {

/** 字号索引 → LVGL 字体指针 */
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
    pinBadge(parent, x, y, badge, kBadgeTall);
}

void pinBadge(lv_obj_t* parent, int x, int y, const PinBadge& badge, const BadgeSize& size) {
    lv_obj_t* rect = lv_obj_create(parent);
    lv_obj_remove_style(rect, 0, LV_PART_SCROLLBAR);
    lv_obj_set_size(rect, size.w, size.h);
    lv_obj_set_pos(rect, x, y);
    lv_obj_set_style_radius(rect, 5, LV_PART_MAIN);
    lv_obj_set_style_bg_color(rect, lv_color_hex(badge.color), LV_PART_MAIN);

    /* 必须清掉默认 padding / border！
     * lv_obj_create 的默认样式带约 10px 的上下 padding 和 1px border，
     * 35px 高的徽章内容区会算成负数（实测 -30），
     * 于是 LV_ALIGN_TOP_MID / BOTTOM_MID 参照的是错误的内容区，
     * 两行文字上下颠倒并互相压住。
     * 清零后内容区 = 35px：TOP_MID 落在 y=2，BOTTOM_MID 落在 y=35-18=17，正好不重叠。 */
    lv_obj_set_style_pad_all(rect, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(rect, 0, LV_PART_MAIN);

    /* 两行文字分别贴上/下沿。行高之和必须小于徽章高度，否则两行会互相压住
     * （50x35 的扁徽章配 12 号 + 16 号字刚好 15+18=33，留 2px 余量）。 */
    if (badge.top && badge.top[0]) {
        lv_obj_t* topLbl = lv_label_create(rect);
        lv_label_set_text(topLbl, badge.top);
        lv_obj_set_style_text_font(topLbl, font_of(size.topFont), 0);
        lv_obj_align(topLbl, LV_ALIGN_TOP_MID, 0, size.topPad);
    }

    if (badge.bottom && badge.bottom[0]) {
        lv_obj_t* botLbl = lv_label_create(rect);
        lv_label_set_text(botLbl, badge.bottom);
        lv_obj_set_style_text_font(botLbl, font_of(size.bottomFont), 0);
        lv_obj_align(botLbl, LV_ALIGN_BOTTOM_MID, 0, size.bottomPad);
    }
}

void rowHint(lv_obj_t* parent, const char* text, int x, int y) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_pos(lbl, x, y);
    lv_label_set_recolor(lbl, true);
}

} // namespace ui_common
