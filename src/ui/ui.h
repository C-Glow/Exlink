/**
 * @file ui.h
 * @brief 公共 UI 组件：顶栏、圆角引脚徽章、底部提示。
 */
#pragma once
#include <lvgl.h>

namespace ui {

/**
 * @brief 引脚徽章的文案与配色。
 *
 * 两种用法，文字内容不同但结构一致：
 * - 侧面引脚图（kBadgeTall）：上排功能名，下排引脚号
 * - 底部 ROW1（kBadgeFlat）：上排引脚号，下排功能名
 *
 * 上下顺序相反，因此用 top/bottom 直接表示每行内容，而不固定字段语义。
 */
struct PinBadge {
    const char* top;    ///< 上排文字
    const char* bottom; ///< 下排文字
    uint32_t    color;  ///< 背景色（RGB888）
};

/** @brief 徽章规格：宽高、两行字号与各自的垂直内缩。 */
struct BadgeSize {
    int w;           ///< 宽度
    int h;           ///< 高度
    int top_font;    ///< 上排字号：10 / 12 / 16
    int bottom_font; ///< 下排字号：10 / 12 / 16
    int top_pad;     ///< 上排距上沿
    int bottom_pad;  ///< 下排距下沿
};

/** @brief 侧面引脚图用的窄高徽章：21x65，上排功能名 12 号、下排引脚号 16 号。 */
constexpr BadgeSize kBadgeTall{21, 65, 12, 16, 0, 0};

/**
 * @brief 底部 ROW1 用的宽扁徽章：50x35（位于 x=205，右边正好贴住 320 屏边）。
 *
 * 12 号字行高 15、16 号字行高 18，合计 33 < 35，两行不会重叠。
 */
constexpr BadgeSize kBadgeFlat{50, 35, 12, 16, 2, 0};

/**
 * @brief 在 parent 顶部创建标题栏（可选左侧返回按钮与标题）。
 * @param parent 父对象。
 * @param title 标题文本。
 * @param show_back 是否显示返回按钮；主菜单传 false。
 * @param back_cb 返回按钮点击回调。
 * @return 标题栏对象。
 */
lv_obj_t* build_top_bar(lv_obj_t* parent, const char* title, bool show_back, lv_event_cb_t back_cb);

/**
 * @brief 绘制引脚徽章。
 * @param parent 父对象。
 * @param x 徽章左上角 X 坐标。
 * @param y 徽章左上角 Y 坐标。
 * @param badge 文案与配色。
 * @param size 宽高、字号与内边距。
 */
void pin_badge(lv_obj_t* parent, int x, int y, const PinBadge& badge, const BadgeSize& size);

/** @brief 绘制窄高规格（kBadgeTall）引脚徽章。 */
void pin_badge(lv_obj_t* parent, int x, int y, const PinBadge& badge);

/** @brief 在指定位置创建底部提示标签（支持文本重着色）。 */
void row_hint(lv_obj_t* parent, const char* text, int x, int y);

} // namespace ui
