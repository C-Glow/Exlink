#pragma once
#include <lvgl.h>

/**
 * 公共 UI 件：返回顶栏、圆角引脚标签、常用样式。
 * 各 App 复用，避免散落样式代码。
 */
namespace ui_common {

struct PinBadge {
    const char* top;    // 上排短文字，如 "GD"
    const char* bottom; // 下排编号，如 "1"
    const char* number; // 引脚序号
    uint32_t color;
};

/**
 * 在 parent 顶部画标题栏：左侧返回按钮（返回回调由调用方给）+ 标题。
 * showBack=false 时不画返回键（主菜单）。
 */
lv_obj_t* buildTopBar(lv_obj_t* parent, const char* title, bool showBack, lv_event_cb_t backCb);

/** 引脚徽章（原 rounded_rectN 样板代码收敛） */
void pinBadge(lv_obj_t* parent, int x, int y, const PinBadge& badge);

/** ROW1 提示标签（各 App 底部通用） */
void rowHint(lv_obj_t* parent, const char* text, int x, int y);

} // namespace ui_common
