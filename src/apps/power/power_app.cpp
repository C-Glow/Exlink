#include "power_app.h"
#include <Arduino.h>
#include <stdio.h>
#include "domain/every.h"
#include "domain/fmt.h"
#include "drivers/digipot.h"
#include "drivers/gpio_out.h"
#include "services/ina.h"
#include "hal/display.h"
#include "hal/log.h"
#include "hal/pins.h"
#include "ui/ui.h"
using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

namespace {

class PowerApp : public App {
public:
    const char* name() const override { return "DC POWER"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);
        drivers::gpio_out::power_set(false);
        // 进入界面会主动关闭输出，记录日志便于排查“自己掉电了”。
        hal::log::info("PWR", "enter, output off");
        services::ina().set_sampling(true);

        // 行距按 28 号字高 30px 对齐，避免数值行重叠；三行结束于 98，让开 y=100 的图表。
        voltLbl_ = makeValueLabel(0xFF0000, 40, 8);
        curLbl_  = makeValueLabel(0x00FF7F, 40, 38);
        wattLbl_ = makeValueLabel(0x00FFFF, 40, 68);

        makeUnitLabel(0xFF0000, "V", 126, 8);
        makeUnitLabel(0x00FF7F, "A", 126, 38);
        makeUnitLabel(0xFFFF00, "W", 121, 68);

        voltChart_ = makeChart(0, 12, 30, 100);
        voltSer_ = lv_chart_add_series(voltChart_, lv_color_hex(0xFF0000), LV_CHART_AXIS_PRIMARY_Y);
        curChart_ = makeChart(0, 100, 30, 153);
        curSer_ = lv_chart_add_series(curChart_, lv_color_hex(0x00FF7F), LV_CHART_AXIS_PRIMARY_Y);

        makeControlButtons();

        PinBadge badges[2] = {{"1", "GND", 0x696969}, {"2", "OUT", 0x8B0000}};
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);
    }

    void onExit() override {
        if (group_) { lv_group_del(group_); group_ = nullptr; }
        services::ina().set_sampling(false);   // 离开界面停采样省电
    }

    void onLoop(uint32_t now_ms) override {
        const domain::InaSample& s = services::ina().sample();
        if (!s.valid) return;

        // 采样每 100ms 更新一次而本函数每帧调用，内容变化时才 set_text，避免重复重排。
        if (s.stamp_ms != shown_stamp_) {
            shown_stamp_ = s.stamp_ms;
            char buf[16];
            domain::format_volts(buf, sizeof(buf), s.volts);
            lv_label_set_text(voltLbl_, buf);
            domain::format_amps(buf, sizeof(buf), s.amps);
            lv_label_set_text(curLbl_, buf);
            domain::format_watts(buf, sizeof(buf), s.watts);
            lv_label_set_text(wattLbl_, buf);
        }

        // 按真实时间推进图表；若按帧计数，帧率变化会拉伸时间轴。
        if (chart_gate_.due(now_ms)) {
            lv_chart_set_next_value(voltChart_, voltSer_, s.volts);
            lv_chart_set_next_value(curChart_, curSer_, s.amps * 100);   // 电流放大 100 倍适配 0..100 量程
        }
    }

public:
    static PowerApp& instance() { static PowerApp app; return app; }

private:
    lv_obj_t* makeValueLabel(uint32_t color, int x, int y) {
        lv_obj_t* lbl = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_color(lbl, lv_color_hex(color), 0);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(lbl, x, y);
        lv_label_set_text(lbl, "0");
        return lbl;
    }

    void makeUnitLabel(uint32_t color, const char* text, int x, int y) {
        lv_obj_t* lbl = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(lbl, x, y);
        char buf[32];
        snprintf(buf, sizeof(buf), "#%06lX %s#", (unsigned long)color, text);
        lv_label_set_text(lbl, buf);
        lv_label_set_recolor(lbl, true);
    }

    lv_obj_t* makeChart(int32_t ymin, int32_t ymax, int x, int y) {
        lv_obj_t* chart = lv_chart_create(lv_scr_act());
        lv_obj_set_style_bg_color(chart, lv_color_hex(0x303030), LV_PART_MAIN);
        lv_obj_set_style_line_color(chart, lv_color_hex(0x696969), LV_PART_MAIN);
        lv_obj_set_size(chart, 260, 50);
        lv_obj_set_pos(chart, x, y);
        lv_chart_set_point_count(chart, 15);
        lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 4, 2, 3, 2, false, 30);
        lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, ymin, ymax);
        lv_obj_set_style_width(chart, 0, LV_PART_INDICATOR);
        lv_obj_set_style_height(chart, 0, LV_PART_INDICATOR);
        lv_chart_set_update_mode(chart, LV_CHART_UPDATE_MODE_SHIFT);
        return chart;
    }

    void makeControlButtons() {
        static lv_style_t focusStyle, btnStyle;
        lv_style_init(&focusStyle);
        lv_style_set_border_color(&focusStyle, lv_color_hex(0xFFD700));
        lv_style_set_border_width(&focusStyle, 3);
        lv_style_init(&btnStyle);
        lv_style_set_bg_color(&btnStyle, lv_color_hex(0x000000));
        lv_style_set_border_color(&btnStyle, lv_color_hex(0x808080));
        lv_style_set_border_width(&btnStyle, 2);

        struct BtnDef { const char* text; lv_event_cb_t cb; int x, y, w, h; };
        const BtnDef defs[] = {
            {LV_SYMBOL_POWER, powerCb,   249, 10, 41, 83},
            {LV_SYMBOL_PLUS,  vupCb,     203, 10, 40, 40},
            {LV_SYMBOL_MINUS, vdownCb,   203, 51, 40, 40},
            {"11V",           v11Cb,     155, 10, 42, 26},
            {"5V",            v5Cb,      155, 37, 42, 26},
            {"3V3",           v3Cb,      155, 64, 42, 26},
        };
        group_ = lv_group_create();
        lv_indev_set_group(hal::display::keypad_indev, group_);
        for (auto& d : defs) {
            lv_obj_t* btn = lv_btn_create(lv_scr_act());
            lv_obj_set_size(btn, d.w, d.h);
            lv_obj_set_pos(btn, d.x, d.y);
            lv_obj_add_style(btn, &btnStyle, 0);
            lv_obj_add_style(btn, &focusStyle, LV_STATE_FOCUSED);
            lv_obj_add_event_cb(btn, d.cb, LV_EVENT_CLICKED, NULL);
            lv_obj_t* lbl = lv_label_create(btn);
            lv_obj_center(lbl);
            lv_label_set_text(lbl, d.text);
            lv_obj_set_style_text_color(lbl, lv_color_hex(strstr(d.text, "V") && d.h == 26 ? 0xFFD700 : 0x87CEEB), 0);
            lv_obj_set_style_text_font(lbl, d.h == 83 ? &lv_font_montserrat_28 : (d.h == 26 ? &lv_font_montserrat_20 : &lv_font_montserrat_24), 0);
            lv_group_add_obj(group_, btn);
        }
        poweronLabel_ = lv_obj_get_child(lv_scr_act(), 0);
    }

    // 预设与增减都走 drivers::digipot::write()，由驱动同步记录值，避免界面与器件输出错位。
    static void powerCb(lv_event_t*) {
        const bool on = !drivers::gpio_out::power_get();
        drivers::gpio_out::power_set(on);
        hal::log::info("PWR", "output %s", on ? "on" : "off");
    }
    static void vupCb(lv_event_t*)   { instance().digipotDec(); }
    static void vdownCb(lv_event_t*) { instance().digipotInc(); }
    static void v11Cb(lv_event_t*)   { drivers::digipot::write(0x10); hal::log::info("PWR", "preset 11V"); }
    static void v5Cb(lv_event_t*)    { drivers::digipot::write(0x2C); hal::log::info("PWR", "preset 5V"); }
    static void v3Cb(lv_event_t*)    { drivers::digipot::write(0x56); hal::log::info("PWR", "preset 3V3"); }

    void digipotDec() {
        uint8_t v = drivers::digipot::value();
        if (v > 0x01) drivers::digipot::write(v - 1);
    }
    void digipotInc() {
        uint8_t v = drivers::digipot::value();
        if (v < 0x7E) drivers::digipot::write(v + 1);
    }

    lv_obj_t* voltLbl_ = nullptr;
    lv_obj_t* curLbl_ = nullptr;
    lv_obj_t* wattLbl_ = nullptr;
    lv_obj_t* voltChart_ = nullptr;
    lv_obj_t* curChart_ = nullptr;
    lv_chart_series_t* voltSer_ = nullptr;
    lv_chart_series_t* curSer_ = nullptr;
    lv_group_t* group_ = nullptr;
    lv_obj_t* poweronLabel_ = nullptr;
    uint32_t shown_stamp_ = 0;
    domain::Every chart_gate_{100};
};

} // namespace

App& power_app() { return PowerApp::instance(); }
