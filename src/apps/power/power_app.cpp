#include "power_app.h"
#include <Arduino.h>
#include <new>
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
        ui::apply_screen(lv_scr_act());
        drivers::gpio_out::power_set(false);
        // 进入界面会主动关闭输出，记录日志便于排查“自己掉电了”。
        hal::log::info("PWR", "enter, output off");
        services::ina().set_sampling(true);

        // 行距按 28 号字高 30px 对齐，避免数值行重叠；三行结束于 98，让开 y=100 的图表。
        voltLbl_ = makeValueLabel(ui::color::kAccent, 40, 8);
        curLbl_  = makeValueLabel(ui::color::kSuccess, 40, 38);
        wattLbl_ = makeValueLabel(ui::color::kWarning, 40, 68);

        makeUnitLabel(ui::color::kAccent, "V", 126, 8);
        makeUnitLabel(ui::color::kSuccess, "A", 126, 38);
        makeUnitLabel(ui::color::kWarning, "W", 121, 68);

        voltChart_ = makeChart(0, 12, 26, 100);
        voltSer_ = lv_chart_add_series(voltChart_, lv_color_hex(ui::color::kAccent), LV_CHART_AXIS_PRIMARY_Y);
        // 电流换算上限为 20A；曲线按 100 倍定点绘制，量程必须覆盖 0..2000。
        curChart_ = makeChart(0, 2000, 26, 153);
        curSer_ = lv_chart_add_series(curChart_, lv_color_hex(ui::color::kSuccess), LV_CHART_AXIS_PRIMARY_Y);

        makeControlButtons();

        PinBadge badges[2] = {{"1", "GND", ui::pin_color::kGround}, {"2", "OUT", ui::pin_color::kPower}};
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#9FB2CC ROW1#", 200, 210);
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
            lv_chart_set_next_value(curChart_, curSer_, s.amps * 100);   // 电流放大 100 倍适配 0..2000 量程
        }
    }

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
        ui::style_chart(chart);
        lv_obj_set_size(chart, 258, 50);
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
        static lv_style_t focusStyle;
        // lv_style_init 只清零不释放旧属性数组；静态样式只初始化一次，避免每次进页面泄漏堆。
        static bool focusStyleInited = false;
        if (!focusStyleInited) {
            focusStyleInited = true;
            lv_style_init(&focusStyle);
            lv_style_set_border_color(&focusStyle, lv_color_hex(ui::color::kAccent));
            lv_style_set_border_width(&focusStyle, 2);
        }

        struct BtnDef { const char* text; lv_event_cb_t cb; int x, y, w, h; };
        const BtnDef defs[] = {
            {LV_SYMBOL_POWER, powerCb,   243, 10, 41, 83},
            {LV_SYMBOL_PLUS,  vupCb,     199, 10, 40, 40},
            {LV_SYMBOL_MINUS, vdownCb,   199, 51, 40, 40},
            {"11V",           v11Cb,     154, 10, 40, 26},
            {"5V",            v5Cb,      154, 37, 40, 26},
            {"3V3",           v3Cb,      154, 64, 40, 26},
        };
        group_ = lv_group_create();
        lv_indev_set_group(hal::display::keypad_indev, group_);
        for (auto& d : defs) {
            const lv_font_t* font = d.h == 83 ? &lv_font_montserrat_28
                                             : (d.h == 26 ? &lv_font_montserrat_20 : &lv_font_montserrat_24);
            lv_obj_t* btn = ui::make_button(lv_scr_act(), d.text, font, d.w, d.h, ui::ButtonKind::kGhost);
            lv_obj_set_pos(btn, d.x, d.y);
            lv_obj_add_style(btn, &focusStyle, LV_STATE_FOCUSED);
            lv_obj_add_event_cb(btn, d.cb, LV_EVENT_CLICKED, this);
            // 电源键是主操作，用强调色；其余按键保持统一文本色，避免多色噪点。
            ui::set_button_text_color(btn, d.h == 83 ? ui::color::kAccent : ui::color::kText);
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
    static void vupCb(lv_event_t* e) {
        auto* self = static_cast<PowerApp*>(lv_event_get_user_data(e));
        if (self) self->digipotDec();
    }
    static void vdownCb(lv_event_t* e) {
        auto* self = static_cast<PowerApp*>(lv_event_get_user_data(e));
        if (self) self->digipotInc();
    }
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

App* power_create() { return new (std::nothrow) PowerApp; }
