#pragma once
#include <lvgl.h>

/**
 * 公共 UI 件：顶栏、圆角引脚标签、底部提示。
 * 各 App 复用，避免同一套样式代码散落 9 份。
 */
namespace ui {

/**
 * 引脚徽章。
 *
 * 两种用法，文字内容不同但结构一致：
 *   - 侧面引脚图（kBadgeTall）：上排=功能名(GD)，下排=引脚号(1)
 *   - 底部 ROW1（kBadgeFlat）：  上排=引脚号(1)，下排=功能名(GND)
 * 两者的上下顺序不同，所以用 top/bottom 两个字段各自表示「哪一行放什么」，
 * 而不是用「top=功能名」这种固定语义，否则总有一处画反。
 */
struct PinBadge {
    const char* top;    // 上排文字
    const char* bottom; // 下排文字
    uint32_t    color;
};

/** 徽章规格：宽 / 高、两行文字的字号、以及两行各自的垂直内缩 */
struct BadgeSize {
    int w;
    int h;
    int top_font;    // 上排字号：10 / 12 / 16
    int bottom_font; // 下排字号：10 / 12 / 16
    int top_pad;     // 上排距上沿
    int bottom_pad;  // 下排距下沿
};

/** 侧面引脚图用的窄高徽章：21x65（上排功能名 12 号，下排引脚号 16 号） */
constexpr BadgeSize kBadgeTall{21, 65, 12, 16, 0, 0};

/**
 * 底部 ROW1 用的宽扁徽章：50x35（205+35=240，正好贴住屏幕下沿）。
 * 上排引脚号用 12 号（行高 15），下排功能名用 16 号（行高 18），
 * 15+18=33 < 35，两行不会互相压住。
 */
constexpr BadgeSize kBadgeFlat{50, 35, 12, 16, 2, 0};

/**
 * 在 parent 顶部画标题栏：左侧返回按钮（返回回调由调用方给）+ 标题。
 * showBack=false 时不画返回键（主菜单）。
 */
lv_obj_t* build_top_bar(lv_obj_t* parent, const char* title, bool show_back, lv_event_cb_t back_cb);

/**
 * 引脚徽章（原 rounded_rectN 样板代码收敛）。
 * size 决定宽高与字号；默认用 kBadgeTall。
 */
void pin_badge(lv_obj_t* parent, int x, int y, const PinBadge& badge, const BadgeSize& size);

/** 同上，尺寸固定为侧面引脚图的窄高规格 21x65 */
void pin_badge(lv_obj_t* parent, int x, int y, const PinBadge& badge);

/** ROW1 提示标签（各 App 底部通用） */
void row_hint(lv_obj_t* parent, const char* text, int x, int y);

} // namespace ui
