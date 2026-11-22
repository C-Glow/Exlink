#include "pinmap_app.h"
#include "ui/ui_common.h"
using ui_common::pinBadge;
using ui_common::PinBadge;
using ui_common::rowHint;

namespace {
// 原 pinmap_init 的 26 个徽章：{顶字, 底字省略, 序号, 颜色}
const PinBadge kRow1[] = {
    {"GD", nullptr, "1",  0x696969}, {"IO", nullptr, "2",  0xA52A2A},
    {"3V", nullptr, "3",  0xFF0000}, {"5V", nullptr, "4",  0xFF0000},
    {"CO", nullptr, "5",  0x008000}, {"PW", nullptr, "6",  0x008000},
    {"SL", nullptr, "7",  0x0000FF}, {"SA", nullptr, "8",  0x0000FF},
    {"DI", nullptr, "9",  0xC71585}, {"CL", nullptr, "10", 0xC71585},
    {"RS", nullptr, "11", 0xC71585}, {"RX", nullptr, "12", 0xFF8C00},
    {"TX", nullptr, "13", 0xFF8C00},
};
const PinBadge kRow2[] = {
    {"GD", nullptr, "14", 0x696969}, {"C0", nullptr, "15", 0x20B2AA},
    {"C1", nullptr, "16", 0x20B2AA}, {"C2", nullptr, "17", 0x20B2AA},
    {"C3", nullptr, "18", 0x20B2AA}, {"C4", nullptr, "19", 0x20B2AA},
    {"C5", nullptr, "20", 0x20B2AA}, {"C6", nullptr, "21", 0x20B2AA},
    {"C7", nullptr, "22", 0x20B2AA}, {"DI", nullptr, "23", 0x006400},
    {"CL", nullptr, "24", 0x006400}, {"RX", nullptr, "25", 0xFF1493},
    {"TX", nullptr, "26", 0xFF1493},
};

class PinmapApp : public App {
public:
    const char* name() const override { return "Pin Map"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        lv_obj_t* l1 = lv_label_create(lv_scr_act());
        lv_label_set_text(l1, "#FFD700 ROW1:MCU and power#");
        lv_obj_set_style_text_font(l1, &lv_font_montserrat_20, 0);
        lv_obj_set_pos(l1, 30, 26);
        lv_label_set_recolor(l1, true);

        lv_obj_t* l2 = lv_label_create(lv_scr_act());
        lv_label_set_text(l2, "#00FFFF ROW2:DLA and DAPlink#");
        lv_obj_set_style_text_font(l2, &lv_font_montserrat_20, 0);
        lv_obj_set_pos(l2, 30, 60);
        lv_label_set_recolor(l2, true);

        int x = 26;
        for (auto& b : kRow1) { pinBadge(lv_scr_act(), x, 110, b); x += 21; }
        x = 26;
        for (auto& b : kRow2) { pinBadge(lv_scr_act(), x, 175, b); x += 21; }
    }
};
} // namespace

App& pinmap_app() {
    static PinmapApp app;
    return app;
}
