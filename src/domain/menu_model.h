#pragma once

/**
 * 主菜单的几何（4 列网格，280x236 面板内，10 项全部可见）。
 *
 * 原来这些常量与换算都写在 home_app 里，verify.sh 的布局断言却要独立算出
 * 同样的坐标 —— 两边各写一份，改一处就不同步。搬到这里后 App 与测试同源。
 *
 * 为什么是 4 列：LVGL 8 的滚动是对被滚对象整块失效（`lv_obj_scroll_by` →
 * `lv_obj_invalidate(obj)`），越界回弹与惯性还会连着重绘好几帧。面板 280x236
 * = 66,080 像素，40MHz SPI 光传输就 26.4ms，一次拖动的每一帧都重绘整块 →
 * 实际掉到 30fps 以下，手感发黏。3 列时 10 项排成 4 行（第 10 项在 y=238，
 * 已在面板外），必须滚动才够得着；改 4 列后 10 项压进 3 行，面板不再滚动，
 * 整块重绘只剩「进入/退出」时的一次。
 */
namespace domain {

constexpr int kMenuCols = 4;
constexpr int kMenuCellW = 66;    // 4*66 + 3*4 间隙 = 276，落在 280 面板内
constexpr int kMenuCellH = 76;
constexpr int kMenuColStep = 70;  // 66 宽 + 4 间隙
constexpr int kMenuRowStep = 78;
constexpr int kMenuPanelX = 20;
constexpr int kMenuPanelY = 4;
constexpr int kMenuPanelW = 280;
constexpr int kMenuPanelH = 236;

struct CellRect { int x, y, w, h; };

inline CellRect menu_cell_rect(int index) {
    if (index < 0) index = 0;
    int col = index % kMenuCols;
    int row = index / kMenuCols;
    return CellRect{kMenuPanelX + col * kMenuColStep,
                    kMenuPanelY + row * kMenuRowStep,
                    kMenuCellW, kMenuCellH};
}

inline int menu_row_count(int item_count) {
    if (item_count <= 0) return 0;
    return (item_count + kMenuCols - 1) / kMenuCols;
}

} // namespace domain
