/**
 * Exlink PC 仿真 —— 布局检查器
 *
 * 目的：把「UI 看着不对」变成可断言的结论，而不是靠肉眼。
 * 检测两类问题：
 *   1. 越界：控件超出父容器（最常见的是超出 320x240 屏幕）
 *   2. 重叠：同一父容器下两个控件的矩形相交（文字压图标、文字压文字）
 *
 * 判定规则：
 *   - 只在「兄弟控件」之间判重叠（不同父级的控件天然可以嵌套）
 *   - 忽略 1px 级别的擦边（浮点与像素取整误差）
 *   - 可滚动容器内的子对象允许超出容器（内容超出时 LVGL 会产生滚动）
 *   - 容器类控件之间不判重叠（多为有意嵌套）
 */
#include "layout_check.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include <lvgl.h>

namespace {

/* ---- 控件类型名（LVGL 8.2 的 lv_obj_class_t 没有 name 字段，只能逐类匹配） ---- */
const char* type_name(lv_obj_t* obj) {
    if (obj == lv_scr_act()) return "screen";
    if (lv_obj_check_type(obj, &lv_label_class)) return "label";
    if (lv_obj_check_type(obj, &lv_btn_class)) return "btn";
    if (lv_obj_check_type(obj, &lv_img_class)) return "img";
    if (lv_obj_check_type(obj, &lv_line_class)) return "line";
    if (lv_obj_check_type(obj, &lv_slider_class)) return "slider";
    if (lv_obj_check_type(obj, &lv_textarea_class)) return "textarea";
    if (lv_obj_check_type(obj, &lv_dropdown_class)) return "dropdown";
    if (lv_obj_check_type(obj, &lv_chart_class)) return "chart";
    if (lv_obj_check_type(obj, &lv_btnmatrix_class)) return "btnmatrix";
    if (lv_obj_check_type(obj, &lv_bar_class)) return "bar";
    if (lv_obj_check_type(obj, &lv_roller_class)) return "roller";
    if (lv_obj_check_type(obj, &lv_obj_class)) return "obj";
    return "obj";
}

/* ---- 控件的可见文本（用于报告里说清是谁压了谁） ---- */
std::string visible_text(lv_obj_t* obj) {
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char* t = lv_label_get_text(obj);
        return t ? std::string(t) : std::string();
    }
    if (lv_obj_check_type(obj, &lv_textarea_class)) {
        const char* t = lv_textarea_get_text(obj);
        return t ? std::string(t) : std::string();
    }
    return std::string();
}

std::string escape(std::string s) {
    std::string out;
    for (char c : s) {
        if (c == '\n') {
            out += "\\n";
        } else if (c >= 32) {
            out += c;
        }
    }
    if (out.size() > 40) out = out.substr(0, 40) + "...";
    return out;
}

struct Rect {
    int x1, y1, x2, y2;
    bool valid() const { return x2 >= x1 && y2 >= y1; }
    int w() const { return x2 - x1 + 1; }
    int h() const { return y2 - y1 + 1; }
};

Rect coords_of(lv_obj_t* obj) {
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    Rect r{(int)a.x1, (int)a.y1, (int)a.x2, (int)a.y2};
    return r;
}

/* 两个矩形相交的面积（>0 才算真重叠） */
int overlap_area(const Rect& a, const Rect& b) {
    int ox = (a.x2 < b.x2 ? a.x2 : b.x2) - (a.x1 > b.x1 ? a.x1 : b.x1) + 1;
    int oy = (a.y2 < b.y2 ? a.y2 : b.y2) - (a.y1 > b.y1 ? a.y1 : b.y1) + 1;
    if (ox <= 0 || oy <= 0) return 0;
    return ox * oy;
}

int  g_outOfBounds = 0;
int  g_overlaps    = 0;

/* 可滚动容器里的内容允许超出容器（会变成滚动），不算 bug */
bool is_scrollable(lv_obj_t* obj) {
    return lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE) &&
           lv_obj_check_type(obj, &lv_obj_class) && !lv_obj_check_type(obj, &lv_label_class);
}

/* 收集一个对象的兄弟矩形（同一父级） */
void check_siblings(lv_obj_t* parent) {
    uint32_t n = lv_obj_get_child_cnt(parent);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t* a = lv_obj_get_child(parent, i);
        if (lv_obj_has_flag(a, LV_OBJ_FLAG_HIDDEN)) continue;
        Rect ra = coords_of(a);
        for (uint32_t j = i + 1; j < n; j++) {
            lv_obj_t* b = lv_obj_get_child(parent, j);
            if (lv_obj_has_flag(b, LV_OBJ_FLAG_HIDDEN)) continue;
            Rect rb = coords_of(b);

            int area = overlap_area(ra, rb);
            if (area <= 0) continue;

            /* 擦边不算重叠：任一方向重叠不足 2px 视为取整误差 */
            int ox = (ra.x2 < rb.x2 ? ra.x2 : rb.x2) - (ra.x1 > rb.x1 ? ra.x1 : rb.x1) + 1;
            int oy = (ra.y2 < rb.y2 ? ra.y2 : rb.y2) - (ra.y1 > rb.y1 ? ra.y1 : rb.y1) + 1;
            if (ox < 2 || oy < 2) continue;

            /* 容器类控件天然包含子控件，但这里比的是兄弟，不受影响；
             * 例外：滚动容器（panel_）与它的兄弟重叠属于正常嵌套，忽略。 */
            bool aIsContainer = lv_obj_check_type(a, &lv_obj_class) && !lv_obj_check_type(a, &lv_label_class);
            bool bIsContainer = lv_obj_check_type(b, &lv_obj_class) && !lv_obj_check_type(b, &lv_label_class);
            if (aIsContainer && bIsContainer) continue; /* 两个容器重叠：多为有意嵌套 */

            g_overlaps++;
            printf("[LAYOUT] OVERLAP  %s%s (%d,%d,%dx%d)  <->  %s%s (%d,%d,%dx%d)  交集 %dpx2\n",
                   type_name(a), visible_text(a).empty() ? "" : ("\"" + escape(visible_text(a)) + "\"").c_str(),
                   ra.x1, ra.y1, ra.w(), ra.h(),
                   type_name(b), visible_text(b).empty() ? "" : ("\"" + escape(visible_text(b)) + "\"").c_str(),
                   rb.x1, rb.y1, rb.w(), rb.h(), area);
        }
    }
}

void walk(lv_obj_t* obj, int depth, lv_obj_t* parent, bool inScrollable) {
    Rect r = coords_of(obj);

    /* 越界检查：控件超出父容器。
     * 可滚动容器里的内容允许超出（内容超出时 LVGL 会产生滚动，属设计）。
     * 豁免要沿祖先链传递：滚动容器里的孙对象（图标、标签）同样允许超出。 */
    bool parentScrollable = inScrollable || (parent && is_scrollable(parent));
    if (parent && !parentScrollable) {
        Rect p = coords_of(parent);
        bool outside = (r.x1 < p.x1) || (r.y1 < p.y1) || (r.x2 > p.x2) || (r.y2 > p.y2);
        if (outside) {
            g_outOfBounds++;
            printf("[LAYOUT] OUTSIDE %*s%s%s (%d,%d,%dx%d) 超出父容器 (%d,%d,%dx%d)\n", depth * 2, "",
                   type_name(obj),
                   visible_text(obj).empty() ? "" : ("\"" + escape(visible_text(obj)) + "\"").c_str(),
                   r.x1, r.y1, r.w(), r.h(), p.x1, p.y1, p.w(), p.h());
        }
    }

    /* 屏幕越界：可滚动容器内的内容不算（滚出去是正常的） */
    if (obj != lv_scr_act() && !parentScrollable) {        if (r.x1 < 0 || r.y1 < 0 || r.x2 > 319 || r.y2 > 239) {
            g_outOfBounds++;
            printf("[LAYOUT] SCREEN %*s%s%s (%d,%d,%dx%d) 超出 320x240 屏幕\n", depth * 2, "",
                   type_name(obj),
                   visible_text(obj).empty() ? "" : ("\"" + escape(visible_text(obj)) + "\"").c_str(),
                   r.x1, r.y1, r.w(), r.h());
        }
    }

    check_siblings(obj);

    uint32_t n = lv_obj_get_child_cnt(obj);
    for (uint32_t i = 0; i < n; i++)
        walk(lv_obj_get_child(obj, i), depth + 1, obj, parentScrollable);
}

} // namespace

namespace layout_check {

int run(const char* screenName) {
    g_outOfBounds = 0;
    g_overlaps    = 0;

    printf("[LAYOUT] ==== 检查界面: %s ====\n", screenName ? screenName : "?");
    walk(lv_scr_act(), 0, nullptr, false);
    printf("[LAYOUT] %s: 越界 %d, 重叠 %d\n", screenName ? screenName : "?", g_outOfBounds,
           g_overlaps);

    return g_outOfBounds + g_overlaps;
}

} // namespace layout_check
