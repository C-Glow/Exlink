#include "i2c_app.h"

#include <stdio.h>

#include "drivers/i2c_scanner.h"
#include "hal/log.h"
#include "ui/ui.h"

using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

namespace {

class I2cApp : public App {
public:
    const char* name() const override { return "I2C SCAN"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        PinBadge badges[3] = {
            {"1", "GND", 0x696969},
            {"7", "SCL", 0x1E90FF},
            {"8", "SDA", 0x1E90FF},
        };
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 126, 205, badges[2], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "#00FFFF I2C Device#");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(title, 35, 26);
        lv_label_set_recolor(title, true);

        area_ = lv_textarea_create(lv_scr_act());
        lv_obj_set_size(area_, 269, 120);
        lv_obj_set_pos(area_, 26, 75);
        scanning_ = false;

        static lv_style_t btnStyle;
        lv_style_init(&btnStyle);
        lv_style_set_bg_color(&btnStyle, lv_color_hex(0xFF0000));
        lv_style_set_border_color(&btnStyle, lv_color_hex(0x000000));
        lv_style_set_border_width(&btnStyle, 2);

        scanBtn_ = lv_btn_create(lv_scr_act());
        lv_obj_add_style(scanBtn_, &btnStyle, 0);
        lv_obj_set_size(scanBtn_, 90, 45);
        lv_obj_set_pos(scanBtn_, 200, 20);
        lv_obj_add_event_cb(scanBtn_, scan_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_t* lbl = lv_label_create(scanBtn_);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(lbl);
        lv_label_set_text(lbl, "SCAN");
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_24, 0);
    }

    void onExit() override {
        scanning_ = false;
    }

    void onLoop(uint32_t) override {
        if (!scanning_) return;
        // 每帧只探测 1 个地址：单次总线超时不可控，多探几个就会让整帧明显卡顿。
        if (nextAddr_ < 127) {
            const int addr = nextAddr_++;
            drivers::i2c_scanner::begin();
            uint8_t error = 0;
            drivers::i2c_scanner::probe((uint8_t)addr, &error);
            char buf[24];
            if (error == 0) {
                lv_textarea_add_text(area_, "I2C device address 0x");
                if (addr < 16) lv_textarea_add_text(area_, "0");
                snprintf(buf, sizeof(buf), "%X\n", addr);
                lv_textarea_add_text(area_, buf);
                found_++;
            } else if (error == 4) {
                unknown_++;
                lv_textarea_add_text(area_, "Unknown error at address 0x");
                if (addr < 16) lv_textarea_add_text(area_, "0");
                snprintf(buf, sizeof(buf), "%X\n", addr);
                lv_textarea_add_text(area_, buf);
            }
        }
        if (nextAddr_ >= 127) {
            lv_textarea_add_text(area_, found_ == 0 ? "No I2C devices found" : "done\n");
            hal::log::info("I2C", "scan done: %d found, %d unknown", found_, unknown_);
            scanning_ = false;
        }
    }

private:
public:
    // 单例访问：onEnter 与事件回调操作同一个对象。
    static I2cApp& instance() { static I2cApp app; return app; }

private:
    static void scan_cb(lv_event_t*) { instance().scan(); }

    void scan() {
        if (scanning_) return;
        lv_textarea_set_text(area_, "");
        lv_textarea_add_text(area_, "Scanning...\n");
        scanning_ = true;
        nextAddr_ = 1;
        found_ = 0;
        unknown_ = 0;
    }

    lv_obj_t* area_ = nullptr;
    lv_obj_t* scanBtn_ = nullptr;
    bool scanning_ = false;
    int nextAddr_ = 1;
    int found_ = 0;
    int unknown_ = 0;
};

} // namespace

App& i2c_app() { return I2cApp::instance(); }
