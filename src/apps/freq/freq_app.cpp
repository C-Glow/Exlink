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

// ============================================================
// 频率计 App（原 FREcount_init / FREcount_task / FREcount_flag）
// ============================================================
namespace {

constexpr long kFreqIntervalMs = 125;   // 采样窗口：125ms 内计数 ×8 = 每秒脉冲数

class FreqApp : public App {
public:
    const char* name() const override { return "FRE Count"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        PinBadge badges[2] = {{"1", "GND", 0x696969}, {"6", "IN", 0x8B0000}};
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "#00FFFF Frequency Counter#");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
        lv_obj_set_pos(title, 35, 26);
        lv_label_set_recolor(title, true);

        freqLbl_ = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_font(freqLbl_, &lv_font_montserrat_42, 0);
        lv_obj_set_pos(freqLbl_, 50, 100);
        lv_label_set_text(freqLbl_, "0");

        lv_obj_t* hz = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_font(hz, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(hz, 256, 110);
        lv_label_set_text(hz, "#FF0000 Hz#");
        lv_label_set_recolor(hz, true);

        drivers::pulse_counter::start();
        lastReadMs_ = 0;   // 让第一帧立即出读数
    }

    void onExit() override {
        drivers::pulse_counter::stop();   // 离开界面停止计数
    }

    void onLoop(uint32_t now_ms) override { // 原 FREcount_task flag==2 分支
        /* 首次进入时 now_ms 是开机以来的毫秒数，不能直接当窗口起点，
         * 否则第一次读数的窗口会是从开机算起的一大段，计数却只有开机后
         * 刚 start() 的那一小段 → 读数偏低。先对齐基准再开始计时。 */
        if (lastReadMs_ == 0) { lastReadMs_ = now_ms; return; }
        const uint32_t win = now_ms - lastReadMs_;
        if (win < kFreqIntervalMs) return;

        /* 换算用「实测窗口」而不是固定 125ms：主循环按帧推进，
         * 实际间隔通常是 125ms 的整数倍帧（仿真下 8×16ms = 128ms），
         * 拿固定值换算会系统性偏高 2~5%。 */
        char buf[16];
        snprintf(buf, sizeof(buf), "%u",
                 (unsigned)domain::pulses_to_hz(drivers::pulse_counter::read_and_reset(), win));
        lv_label_set_text(freqLbl_, buf);
        lastReadMs_ = now_ms;
    }

private:
public:
    /* 单例访问：工厂函数 freqapp_app() 也走这里，保证 onEnter 与事件回调操作的是同一个对象 */
    static FreqApp& instance() { static FreqApp app; return app; }

    lv_obj_t* freqLbl_ = nullptr;
    uint32_t lastReadMs_ = 0;
};

} // namespace

App& freq_app() { return FreqApp::instance(); }
