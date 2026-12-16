#include "pinmap_app.h"
#include "ui/ui.h"
using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

namespace {
// 26 个徽章：{上排功能名, 下排引脚号, 颜色}
const PinBadge kRow1[] = {
    {"GD", "1", 0x696969}, {"IO", "2", 0xA52A2A},
    {"3V", "3", 0xFF0000}, {"5V", "4", 0xFF0000},
    {"CO", "5", 0x008000}, {"PW", "6", 0x008000},
    {"SL", "7", 0x0000FF}, {"SA", "8", 0x0000FF},
    {"DI", "9", 0xC71585}, {"CL", "10", 0xC71585},
    {"RS", "11", 0xC71585}, {"RX", "12", 0xFF8C00},
    {"TX", "13", 0xFF8C00},
};
const PinBadge kRow2[] = {
    {"GD", "14", 0x696969}, {"C0", "15", 0x20B2AA},
    {"C1", "16", 0x20B2AA}, {"C2", "17", 0x20B2AA},
    {"C3", "18", 0x20B2AA}, {"C4", "19", 0x20B2AA},
    {"C5", "20", 0x20B2AA}, {"C6", "21", 0x20B2AA},
    {"C7", "22", 0x20B2AA}, {"DI", "23", 0x006400},
    {"CL", "24", 0x006400}, {"RX", "25", 0xFF1493},
    {"TX", "26", 0xFF1493},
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

        // 13 列在 320 宽内居中：徽章宽 20、间距 4，左右各留 6；两排均不贴屏幕底边。
        constexpr ui::BadgeSize kPinSize{20, 65, 12, 16, 0, 0};
        int x = 6;
        for (auto& b : kRow1) { pin_badge(lv_scr_act(), x, 98, b, kPinSize); x += 24; }
        x = 6;
        for (auto& b : kRow2) { pin_badge(lv_scr_act(), x, 168, b, kPinSize); x += 24; }
    }
};
} // namespace

App& pinmap_app() {
    static PinmapApp app;
    return app;
}
