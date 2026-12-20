/**
 * @file ui.h
 * @brief 公共 UI 组件与视觉规范：配色、按钮、输入控件、图表底板、顶栏与引脚徽章。
 *
 * 各 App 只引用这里的调色板与样式函数，避免在页面内散落高饱和纯色与默认主题灰。
 */
#pragma once
#include <lvgl.h>

namespace ui {

/** @brief 全局配色（RGB888）。深色底 + 单一亮蓝强调色，语义色只用于数值与状态。 */
namespace color {
constexpr uint32_t kBg           = 0x000000; ///< 屏幕底色，与主菜单图标黑底融合
constexpr uint32_t kSurface      = 0x101B2D; ///< 输入框、图表等卡片底板
constexpr uint32_t kSurfaceAlt   = 0x18283F; ///< 常规按钮、键盘按键
constexpr uint32_t kSurfacePress = 0x223A59; ///< 按下/激活态底色
constexpr uint32_t kBorder       = 0x243B59; ///< 常规描边
constexpr uint32_t kGrid         = 0x1A2C44; ///< 图表网格线
constexpr uint32_t kAxis         = 0x3B5578; ///< 图表刻度线
constexpr uint32_t kText         = 0xE8F1FF; ///< 主文本
constexpr uint32_t kTextDim      = 0x9FB2CC; ///< 次要文本、单位、行提示
constexpr uint32_t kTextMuted    = 0x64748B; ///< 占位与禁用提示
constexpr uint32_t kAccent       = 0x38BDF8; ///< 主强调色：电压/操作控件
constexpr uint32_t kAccentDeep   = 0x0EA5E9; ///< 主强调色按下态
constexpr uint32_t kAccent2      = 0xA78BFA; ///< 次强调色：占空比/vpp 等辅助量
constexpr uint32_t kSuccess      = 0x34D399; ///< 电流/运行中/下限
constexpr uint32_t kSuccessDeep  = 0x10B981; ///< 运行态按下
constexpr uint32_t kWarning      = 0xFBBF24; ///< 功率/上限/2048 达成
constexpr uint32_t kDanger       = 0xF87171; ///< 错误/危险
constexpr uint32_t kOnAccent     = 0x06121F; ///< 亮色填充上的深色文字
} // namespace color

/** @brief 引脚徽章色板：按功能分组的中低明度色，保证白字对比度。 */
namespace pin_color {
constexpr uint32_t kGround  = 0x5B6B82; ///< GND
constexpr uint32_t kPower   = 0xA64E5B; ///< 电源 3V3/5V/OUT
constexpr uint32_t kControl = 0x1E7E5C; ///< PWM/计数/控制类输出
constexpr uint32_t kI2c     = 0x2C6DB5; ///< I2C SCL/SDA
constexpr uint32_t kUart    = 0x9A5F24; ///< UART/DSO 模拟输入
constexpr uint32_t kAnalog  = 0x16787A; ///< ADC 通道
constexpr uint32_t kViolet  = 0x8E4A9E; ///< DAPlink 调试线
constexpr uint32_t kBrown   = 0x8B5E3C; ///< 普通 IO
constexpr uint32_t kPink    = 0xA84C86; ///< 第二组 RX/TX
constexpr uint32_t kGreenDeep = 0x256B4D; ///< 第二组调试线
} // namespace pin_color

/** @brief 统一屏幕底色（纯黑）。 */
void apply_screen(lv_obj_t* scr);

/** @brief 按钮外观：Primary 主要操作，Success 运行中，Ghost 深色常规按钮。 */
enum class ButtonKind { kPrimary, kSuccess, kGhost };

/**
 * @brief 创建统一样式的圆角按钮（内含居中标签）。
 * @param parent 父对象。
 * @param text 按钮文案。
 * @param font 标签字体。
 * @param w 宽度。
 * @param h 高度。
 * @param kind 外观种类。
 * @return 按钮对象。
 */
lv_obj_t* make_button(lv_obj_t* parent, const char* text, const lv_font_t* font, int w, int h,
                      ButtonKind kind = ButtonKind::kPrimary);

/** @brief 切换按钮外观（用于 OPEN/CLOSE 状态切换），同时更新标签文字颜色。 */
void set_button_kind(lv_obj_t* btn, ButtonKind kind);

/** @brief 单独设置按钮内标签颜色（Ghost 按钮按语义着色时使用）。 */
void set_button_text_color(lv_obj_t* btn, uint32_t rgb);

/** @brief 统一输入框样式：深色卡片底板、细描边、聚焦点亮边框、弱化占位文字。 */
void style_textarea(lv_obj_t* ta);

/** @brief 统一下拉框样式（含展开列表与选中高亮）。 */
void style_dropdown(lv_obj_t* dd);

/** @brief 统一图表底板：深色卡片 + 低对比网格与刻度。 */
void style_chart(lv_obj_t* chart);

/** @brief 统一软键盘配色：深色按键、亮色按下态，替代默认灰块。 */
void style_keyboard(lv_obj_t* kb);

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
