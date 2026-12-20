#include "ui/ui.h"

namespace ui {

namespace {

struct ButtonPalette {
    uint32_t bg;
    uint32_t pressed;
    uint32_t fg;
    uint32_t border;
    int      borderWidth;
};

ButtonPalette palette_of(ButtonKind kind) {
    switch (kind) {
    case ButtonKind::kSuccess:
        return {color::kSuccess, color::kSuccessDeep, color::kOnAccent, color::kSuccess, 0};
    case ButtonKind::kGhost:
        return {color::kSurfaceAlt, color::kSurfacePress, color::kText, color::kBorder, 1};
    case ButtonKind::kPrimary:
    default:
        return {color::kAccent, color::kAccentDeep, color::kOnAccent, color::kAccent, 0};
    }
}

} // namespace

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

void apply_screen(lv_obj_t* scr) {
    lv_obj_set_style_bg_color(scr, lv_color_hex(color::kBg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);
}

void set_button_text_color(lv_obj_t* btn, uint32_t rgb) {
    if (!btn) return;
    const uint32_t n = lv_obj_get_child_cnt(btn);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t* child = lv_obj_get_child(btn, i);
        if (lv_obj_check_type(child, &lv_label_class)) {
            lv_obj_set_style_text_color(child, lv_color_hex(rgb), 0);
        }
    }
}

void set_button_kind(lv_obj_t* btn, ButtonKind kind) {
    if (!btn) return;
    const ButtonPalette p = palette_of(kind);
    lv_obj_set_style_bg_color(btn, lv_color_hex(p.bg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(p.pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(btn, lv_color_hex(p.border), LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, p.borderWidth, LV_PART_MAIN);
    lv_obj_set_style_radius(btn, 8, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_width(btn, 0, LV_PART_MAIN);
    set_button_text_color(btn, p.fg);
}

lv_obj_t* make_button(lv_obj_t* parent, const char* text, const lv_font_t* font, int w, int h,
                      ButtonKind kind) {
    lv_obj_t* btn = lv_btn_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(lbl);
    set_button_kind(btn, kind);
    return btn;
}

void style_textarea(lv_obj_t* ta) {
    lv_obj_set_style_bg_color(ta, lv_color_hex(color::kSurface), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(ta, lv_color_hex(color::kBorder), LV_PART_MAIN);
    lv_obj_set_style_border_width(ta, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(ta, 8, LV_PART_MAIN);
    lv_obj_set_style_text_color(ta, lv_color_hex(color::kText), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ta, lv_color_hex(color::kAccent), LV_PART_CURSOR);
    lv_obj_set_style_text_color(ta, lv_color_hex(color::kTextMuted), LV_PART_TEXTAREA_PLACEHOLDER);
    // 聚焦时点亮边框，明确当前输入目标。
    lv_obj_set_style_border_color(ta, lv_color_hex(color::kAccent), LV_PART_MAIN | LV_STATE_FOCUSED);
    // 统一内边距，文本不贴边；各页面尺寸已按 5px 内边距留出余量。
    lv_obj_set_style_pad_left(ta, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_right(ta, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_top(ta, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(ta, 5, LV_PART_MAIN);
}

void style_dropdown(lv_obj_t* dd) {
    lv_obj_set_style_bg_color(dd, lv_color_hex(color::kSurface), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(dd, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(dd, lv_color_hex(color::kBorder), LV_PART_MAIN);
    lv_obj_set_style_border_width(dd, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(dd, 8, LV_PART_MAIN);
    lv_obj_set_style_text_color(dd, lv_color_hex(color::kText), LV_PART_MAIN);
    // LVGL 8.2 的 draw_main 不按符号宽度裁剪文本，94px 宽的下拉框用默认 20px 字体会让
    // "115200" 压到右侧箭头；选用 16px 并收窄右内边距，给箭头留出独立空间。
    lv_obj_set_style_text_font(dd, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_bg_color(dd, lv_color_hex(color::kSurfaceAlt), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(dd, lv_color_hex(color::kAccent), LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_pad_left(dd, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_right(dd, 6, LV_PART_MAIN);
    lv_obj_set_style_text_color(dd, lv_color_hex(color::kTextDim), LV_PART_INDICATOR);

    // 展开列表在首次打开时才创建，此时对象尚未生成，跳过即可。
    lv_obj_t* list = lv_dropdown_get_list(dd);
    if (!list) return;
    lv_obj_set_style_bg_color(list, lv_color_hex(color::kSurface), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(list, lv_color_hex(color::kBorder), LV_PART_MAIN);
    lv_obj_set_style_border_width(list, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(list, 8, LV_PART_MAIN);
    lv_obj_set_style_text_color(list, lv_color_hex(color::kText), LV_PART_MAIN);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_16, LV_PART_SELECTED);
    lv_obj_set_style_text_color(list, lv_color_hex(color::kText), LV_PART_SELECTED);
    lv_obj_set_style_bg_color(list, lv_color_hex(color::kAccent), LV_PART_SELECTED);
    lv_obj_set_style_text_color(list, lv_color_hex(color::kOnAccent),
                                LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(list, lv_color_hex(color::kAccent),
                              LV_PART_SELECTED | LV_STATE_CHECKED);
}

void style_chart(lv_obj_t* chart) {
    lv_obj_set_style_bg_color(chart, lv_color_hex(color::kSurface), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chart, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(chart, lv_color_hex(color::kBorder), LV_PART_MAIN);
    lv_obj_set_style_border_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(chart, 8, LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, lv_color_hex(color::kGrid), LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, lv_color_hex(color::kAxis), LV_PART_TICKS);
    lv_obj_set_style_text_color(chart, lv_color_hex(color::kTextMuted), LV_PART_TICKS);
}

void style_keyboard(lv_obj_t* kb) {
    // 左右各收窄 4%，避免贴近屏幕边缘；键盘本身不允许被拖动滚动。
    lv_obj_set_width(kb, lv_pct(92));
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_clear_flag(kb, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(kb, lv_color_hex(color::kSurface), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(kb, lv_color_hex(color::kBorder), LV_PART_MAIN);
    lv_obj_set_style_border_width(kb, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(kb, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(kb, 4, LV_PART_MAIN);

    lv_obj_set_style_bg_color(kb, lv_color_hex(color::kSurfaceAlt), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(color::kText), LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, lv_color_hex(color::kBorder), LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 5, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(color::kAccentDeep), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(kb, lv_color_hex(color::kOnAccent), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(kb, lv_color_hex(color::kSurfacePress), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(kb, lv_color_hex(color::kSurfacePress), LV_PART_ITEMS | LV_STATE_FOCUS_KEY);
}

lv_obj_t* build_top_bar(lv_obj_t* parent, const char* title, bool show_back, lv_event_cb_t back_cb) {
    lv_obj_t* bar = lv_obj_create(parent);
    lv_obj_remove_style(bar, 0, LV_PART_SCROLLBAR);
    lv_obj_set_size(bar, 320, 26);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(color::kSurface), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);

    if (show_back && back_cb) {
        lv_obj_t* back = make_button(bar, LV_SYMBOL_LEFT, &lv_font_montserrat_14, 34, 22, ButtonKind::kGhost);
        lv_obj_align(back, LV_ALIGN_LEFT_MID, 4, 0);
        lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, NULL);
    }

    lv_obj_t* titleLbl = lv_label_create(bar);
    lv_obj_align(titleLbl, LV_ALIGN_LEFT_MID, show_back ? 46 : 10, 0);
    lv_label_set_text(titleLbl, title);
    lv_obj_set_style_text_color(titleLbl, lv_color_hex(color::kText), 0);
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
    lv_obj_set_style_bg_opa(rect, LV_OPA_COVER, LV_PART_MAIN);

    // lv_obj_create 默认带约 10px 内边距与 1px 边框，会使 35px 高徽章的内容区
    // 变成负数，导致 TOP_MID/BOTTOM_MID 对齐错位；清零后内容区等于徽章高度。
    lv_obj_set_style_pad_all(rect, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(rect, 0, LV_PART_MAIN);

    // 两行分别贴上/下沿，行高之和须小于徽章高度，否则会相互压住。
    // 徽章色板均为中低明度色，统一用近白文字保证可读性。
    const uint32_t textColor = 0xF8FAFF;
    if (badge.top && badge.top[0]) {
        lv_obj_t* topLbl = lv_label_create(rect);
        lv_label_set_text(topLbl, badge.top);
        lv_obj_set_style_text_font(topLbl, font_of(size.top_font), 0);
        lv_obj_set_style_text_color(topLbl, lv_color_hex(textColor), 0);
        lv_obj_align(topLbl, LV_ALIGN_TOP_MID, 0, size.top_pad);
    }

    if (badge.bottom && badge.bottom[0]) {
        lv_obj_t* botLbl = lv_label_create(rect);
        lv_label_set_text(botLbl, badge.bottom);
        lv_obj_set_style_text_font(botLbl, font_of(size.bottom_font), 0);
        lv_obj_set_style_text_color(botLbl, lv_color_hex(textColor), 0);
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
