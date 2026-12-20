#include "pinmap_app.h"
#include <new>
#include "ui/ui.h"
using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

namespace {
// 26 个徽章：{上排功能名, 下排引脚号, 颜色}；色板与 ui::pin_color 对应，同一功能跨页面同色。
const PinBadge kRow1[] = {
    {"GD", "1", ui::pin_color::kGround}, {"IO", "2", ui::pin_color::kBrown},
    {"3V", "3", ui::pin_color::kPower}, {"5V", "4", ui::pin_color::kPower},
    {"CO", "5", ui::pin_color::kControl}, {"PW", "6", ui::pin_color::kControl},
    {"SL", "7", ui::pin_color::kI2c}, {"SA", "8", ui::pin_color::kI2c},
    {"DI", "9", ui::pin_color::kViolet}, {"CL", "10", ui::pin_color::kViolet},
    {"RS", "11", ui::pin_color::kViolet}, {"RX", "12", ui::pin_color::kUart},
    {"TX", "13", ui::pin_color::kUart},
};
const PinBadge kRow2[] = {
    {"GD", "14", ui::pin_color::kGround}, {"C0", "15", ui::pin_color::kAnalog},
    {"C1", "16", ui::pin_color::kAnalog}, {"C2", "17", ui::pin_color::kAnalog},
    {"C3", "18", ui::pin_color::kAnalog}, {"C4", "19", ui::pin_color::kAnalog},
    {"C5", "20", ui::pin_color::kAnalog}, {"C6", "21", ui::pin_color::kAnalog},
    {"C7", "22", ui::pin_color::kAnalog}, {"DI", "23", ui::pin_color::kGreenDeep},
    {"CL", "24", ui::pin_color::kGreenDeep}, {"RX", "25", ui::pin_color::kPink},
    {"TX", "26", ui::pin_color::kPink},
};

class PinmapApp : public App {
public:
    const char* name() const override { return "Pin Map"; }

    void onEnter() override {
        ui::apply_screen(lv_scr_act());

        lv_obj_t* l1 = lv_label_create(lv_scr_act());
        lv_label_set_text(l1, "ROW1:MCU and power");
        lv_obj_set_style_text_color(l1, lv_color_hex(ui::color::kText), 0);
        lv_obj_set_style_text_font(l1, &lv_font_montserrat_20, 0);
        lv_obj_set_pos(l1, 30, 26);

        lv_obj_t* l2 = lv_label_create(lv_scr_act());
        lv_label_set_text(l2, "ROW2:DLA and DAPlink");
        lv_obj_set_style_text_color(l2, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_style_text_font(l2, &lv_font_montserrat_20, 0);
        lv_obj_set_pos(l2, 30, 60);

        // 13 列收进 [26,284] 安全区：徽章宽 18、步进 20，文字居中且互不重叠。
        constexpr ui::BadgeSize kPinSize{18, 65, 10, 12, 0, 0};
        int x = 26;
        for (auto& b : kRow1) { pin_badge(lv_scr_act(), x, 98, b, kPinSize); x += 20; }
        x = 26;
        for (auto& b : kRow2) { pin_badge(lv_scr_act(), x, 168, b, kPinSize); x += 20; }
    }
};
} // namespace

App* pinmap_create() {
    return new (std::nothrow) PinmapApp;
}
