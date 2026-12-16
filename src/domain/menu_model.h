#pragma once

/**
 * @file menu_model.h
 * @brief 主菜单几何模型：4 列网格，全部项落在 280x236 面板内。
 *
 * App 与布局测试共用这里的常量和换算，保证坐标同源。
 * 采用 4 列使全部项无需滚动：LVGL 8 滚动时会整块失效重绘，
 * 在 40 MHz SPI 下单帧传输时间过长，会明显拉低帧率。
 */
namespace domain {

constexpr int kMenuCols = 4;
constexpr int kMenuCellW = 66;    ///< 4*66 + 3*4 间隙 = 276，落在 280 面板内
constexpr int kMenuCellH = 76;
constexpr int kMenuColStep = 70;  ///< 66 宽 + 4 间隙
constexpr int kMenuRowStep = 78;
constexpr int kMenuPanelX = 20;
constexpr int kMenuPanelY = 4;
constexpr int kMenuPanelW = 280;
constexpr int kMenuPanelH = 236;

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

} // namespace domain
