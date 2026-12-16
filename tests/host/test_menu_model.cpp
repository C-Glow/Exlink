/**
 * @file test_menu_model.cpp
 * @brief 主菜单网格布局模型单测。
 */
#include "check.h"
#include "domain/menu_model.h"

void test_menu_model() {
    // U09：主菜单 4 列网格。这些坐标同时被 home_app 渲染和 verify.sh 的
    // 布局断言使用，改一处就必须让这里失败。
    const domain::CellRect r0 = domain::menu_cell_rect(0);
    CHECK(r0.x == 20 && r0.y == 4 && r0.w == 66 && r0.h == 76);
    const domain::CellRect r1 = domain::menu_cell_rect(1);
    CHECK(r1.x == 90 && r1.y == 4);
    const domain::CellRect r2 = domain::menu_cell_rect(2);
    CHECK(r2.x == 160 && r2.y == 4);
    const domain::CellRect r3 = domain::menu_cell_rect(3);
    CHECK(r3.x == 230 && r3.y == 4);
    const domain::CellRect r4 = domain::menu_cell_rect(4);   // 换行
    CHECK(r4.x == 20 && r4.y == 82);
    const domain::CellRect r7 = domain::menu_cell_rect(7);   // 第二行最后一格
    CHECK(r7.x == 230 && r7.y == 82);
    // 10 项必须全部落在 236 高的面板内；溢出会触发滚动并使面板失效重绘，导致掉帧。
    const domain::CellRect r9 = domain::menu_cell_rect(9);
    CHECK(r9.x == 90 && r9.y == 160);
    CHECK(r9.y + r9.h <= domain::kMenuPanelY + domain::kMenuPanelH);

    // 越界索引夹到 0，不能算出屏幕外的坐标。
    const domain::CellRect neg = domain::menu_cell_rect(-1);
    CHECK(neg.x == 20 && neg.y == 4);

    // 10 项 = 3 行（4/4/2）。
    CHECK(domain::menu_row_count(10) == 3);
    CHECK(domain::menu_row_count(9) == 3);
    CHECK(domain::menu_row_count(0) == 0);
    CHECK(domain::menu_row_count(-1) == 0);
}
