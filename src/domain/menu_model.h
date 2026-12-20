#pragma once

/**
 * @file menu_model.h
 * @brief 主菜单几何模型：4 列网格与单列纵向列表各自使用独立面板。
 *
 * App 与布局测试共用这里的常量和换算，保证坐标同源。
 * 网格模式采用 4 列使全部项无需滚动：LVGL 8 滚动时会整块失效重绘，
 * 在 40 MHz SPI 下单帧传输时间过长，会明显拉低帧率；列表模式按需开启纵向滚动。
 */
namespace domain {

constexpr int kMenuCols = 4;
constexpr int kMenuCellW = 63;    ///< 4*63 + 3*2 间隙 = 258，落在 258 面板内
constexpr int kMenuCellH = 76;
constexpr int kMenuColStep = 65;  ///< 63 宽 + 2 间隙
constexpr int kMenuRowStep = 78;
constexpr int kMenuPanelX = 26;
constexpr int kMenuPanelY = 4;
constexpr int kMenuPanelW = 258;
constexpr int kMenuPanelH = 236;

// 列表模式：全屏滚动容器，每行一个 App，图标在左、文字在右。
// 行高按 60px 图标对象（约 0.8 倍绘制）设计，上下留白避免图标压到行边框。
constexpr int kMenuListPanelX = 0;
constexpr int kMenuListPanelY = 0;
constexpr int kMenuListPanelW = 320;
constexpr int kMenuListPanelH = 240;
constexpr int kMenuListRowX = 24;       ///< 左右各留 24px，滚动条落在右侧留白中
constexpr int kMenuListRowW = 272;
constexpr int kMenuListRowH = 72;
constexpr int kMenuListRowGap = 6;
constexpr int kMenuListRowStep = kMenuListRowH + kMenuListRowGap;
constexpr int kMenuListPadTop = 6;
constexpr int kMenuListPadBottom = 6;

/** @brief 菜单格子的矩形区域。 */
struct CellRect { int x, y, w, h; };

/**
 * @brief 计算第 @p index 项的格子矩形。
 * @param index 从 0 起的菜单项下标；负数按 0 处理。
 * @return 格子矩形坐标与尺寸。
 */
inline CellRect menu_cell_rect(int index) {
    if (index < 0) index = 0;
    int col = index % kMenuCols;
    int row = index / kMenuCols;
    return CellRect{kMenuPanelX + col * kMenuColStep,
                    kMenuPanelY + row * kMenuRowStep,
                    kMenuCellW, kMenuCellH};
}

/**
 * @brief 计算容纳 @p item_count 项所需的行数。
 * @param item_count 菜单项数量。
 * @return 行数；非正数返回 0。
 */
inline int menu_row_count(int item_count) {
    if (item_count <= 0) return 0;
    return (item_count + kMenuCols - 1) / kMenuCols;
}

/**
 * @brief 计算列表模式第 @p index 行的矩形区域（屏幕绝对坐标）。
 * @param index 从 0 起的菜单项下标；负数按 0 处理。
 * @return 行的坐标与尺寸。
 */
inline CellRect menu_list_row_rect(int index) {
    if (index < 0) index = 0;
    return CellRect{kMenuListRowX, kMenuListPanelY + kMenuListPadTop + index * kMenuListRowStep,
                    kMenuListRowW, kMenuListRowH};
}

/** @brief 列表模式 @p item_count 项的总内容高度，含顶部与底部留白。 */
inline int menu_list_content_height(int item_count) {
    if (item_count <= 0) return 0;
    return kMenuListPadTop + item_count * kMenuListRowStep - kMenuListRowGap + kMenuListPadBottom;
}

/** @brief 列表模式最大纵向滚动距离；内容未超过面板时可滚动距离为 0。 */
inline int menu_list_scroll_max(int item_count) {
    const int content_h = menu_list_content_height(item_count);
    return content_h > kMenuListPanelH ? content_h - kMenuListPanelH : 0;
}

} // namespace domain
