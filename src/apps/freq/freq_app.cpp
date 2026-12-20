#include "freq_app.h"

#include <Arduino.h>
#include <stdio.h>
#include "domain/freq_measure.h"
#include "drivers/pulse_counter.h"
#include "hal/pins.h"
#include "ui/ui.h"

using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

namespace {

constexpr long kFreqIntervalMs = 125;   // 采样窗口：125ms 内计数 ×8 = 每秒脉冲数

class FreqApp : public App {
public:
    const char* name() const override { return "FRE Count"; }

    void onEnter() override {
        ui::apply_screen(lv_scr_act());

        PinBadge badges[2] = {{"1", "GND", ui::pin_color::kGround}, {"6", "IN", ui::pin_color::kControl}};
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#9FB2CC ROW1#", 200, 210);

        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "Frequency Counter");
        lv_obj_set_style_text_color(title, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
        lv_obj_set_pos(title, 35, 26);

        freqLbl_ = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_color(freqLbl_, lv_color_hex(ui::color::kText), 0);
        lv_obj_set_style_text_font(freqLbl_, &lv_font_montserrat_42, 0);
        lv_obj_set_pos(freqLbl_, 50, 100);
        lv_label_set_text(freqLbl_, "0");

        lv_obj_t* hz = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_color(hz, lv_color_hex(ui::color::kAccent), 0);
        lv_obj_set_style_text_font(hz, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(hz, 240, 110);
        lv_label_set_text(hz, "Hz");

        drivers::pulse_counter::start();
        lastReadMs_ = 0;   // 0 表示尚未对齐窗口起点
    }

    void onExit() override {
        drivers::pulse_counter::stop();   // 离开界面停止计数
    }

    void onLoop(uint32_t now_ms) override {
        // 首次进入先对齐窗口起点，否则会把开机以来的时间当作采样窗口导致读数偏低。
        if (lastReadMs_ == 0) { lastReadMs_ = now_ms; return; }
        const uint32_t win = now_ms - lastReadMs_;
        if (win < kFreqIntervalMs) return;

        // 按实测窗口换算；主循环按帧推进，实际间隔偏离 125ms 固定值会引入系统误差。
        char buf[16];
        snprintf(buf, sizeof(buf), "%u",
                 (unsigned)domain::pulses_to_hz(drivers::pulse_counter::read_and_reset(), win));
        lv_label_set_text(freqLbl_, buf);
        lastReadMs_ = now_ms;
    }

private:
public:
    // 单例访问：onEnter 与事件回调操作同一个对象。
    static FreqApp& instance() { static FreqApp app; return app; }

    lv_obj_t* freqLbl_ = nullptr;
    uint32_t lastReadMs_ = 0;
};

} // namespace

App& freq_app() { return FreqApp::instance(); }
