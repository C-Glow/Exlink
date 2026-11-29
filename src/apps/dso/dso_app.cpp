#include "dso_app.h"

#include <Arduino.h>
#include <stdio.h>

#include "domain/units.h"
#include "hal/pins.h"
#include "hal/adc_stream.h"
#include "hal/log.h"
#include "ui/ui.h"

using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

// ============================================================
// DSO 示波器 App（原 DSO_init / DSO_task / DSO_flag）
// ============================================================
namespace {

/* DSO 参数：
 *   kChartPoints  = 图表上显示的点数（= lv_chart_set_point_count）
 *   kSampleHz    = ADC 连续采样率。20kHz → 每帧(16.7ms)约 333 点，
 *                   足够画出 1kHz 信号的波形细节。
 *   kBatchSamples= 每帧用 analogRead 采的点数。
 *                   16 次 × ~75μs ≈ 1.2ms，只占预算的 7%，
 *                   换来「整机不因为示波器而掉帧」。
 *   kDrawPoints  = 每帧喂给 chart 的点数（= 本帧采到的点数）。
 *                   chart 共 64 点，每帧推进 16 点 → 4 帧滚动一遍，
 *                   波形连续且不会因「取不到 64 点」而卡住。 */
constexpr int kChartPoints   = 64;
constexpr uint32_t kSampleHz = 20000;
constexpr int kBatchSamples  = 16;
/* 每 N 帧重绘一次波形。1=每帧画（24fps，最流畅但最慢）；
 * 2=隔帧画（42fps，波形 21Hz，推荐）。 */
constexpr int kDrawEveryNFrames = 2;

class DsoApp : public App {
public:
    const char* name() const override { return "Simple DSO"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        /* 启动采样会话（重置环形缓冲）。
         * 原来每帧 64 次 analogRead() ≈ 4.8ms，吃掉 60fps 预算的 29%；
         * 现在每帧只采 16 次 ≈ 1.2ms，数据进缓冲后由 onLoop 非阻塞取用。 */
        hal::adc::start(hal::pins::ADC_PIN_B, kSampleHz);
        /* 采样率与引脚是波形不对时的第一嫌疑人，进界面就记一条。 */
        hal::log::info("DSO", "adc start %lu Hz, pin=%d", static_cast<unsigned long>(kSampleHz),
                       static_cast<int>(hal::pins::ADC_PIN_B));

        chart_ = lv_chart_create(lv_scr_act());
        lv_obj_set_size(chart_, 269, 165);
        /* y=34 而不是 30：上方 max/min/vpp 标签在 y=10，字号 20 行高 22，
         * 结束于 y=32，图表从 30 起会压住它们（基线就是 30，真机上也压）。
         * 下移 4px 后标签与图表之间留出 2px，图表底部 199 仍让开 y=205 的徽章。 */
        lv_obj_set_pos(chart_, 26, 34);
        lv_obj_set_style_bg_color(chart_, lv_color_hex(0x303030), LV_PART_MAIN);
        lv_obj_set_style_line_color(chart_, lv_color_hex(0x696969), LV_PART_MAIN);
        lv_chart_set_point_count(chart_, kChartPoints);
        lv_chart_set_div_line_count(chart_, 7, 11);
        lv_chart_set_axis_tick(chart_, LV_CHART_AXIS_PRIMARY_Y, 4, 2, 7, 2, false, 30);
        lv_chart_set_range(chart_, LV_CHART_AXIS_PRIMARY_Y, 0, 4095);
        lv_obj_set_style_width(chart_, 0, LV_PART_INDICATOR);
        lv_obj_set_style_height(chart_, 0, LV_PART_INDICATOR);
        lv_chart_set_update_mode(chart_, LV_CHART_UPDATE_MODE_SHIFT);
        ser_ = lv_chart_add_series(chart_, lv_color_hex(0xFFFF00), LV_CHART_AXIS_PRIMARY_Y);

        maxLbl_ = makeStatLabel(0xFF0000, 75, 10, "max", 30, 10);
        minLbl_ = makeStatLabel(0x00FF7F, 160, 10, "min", 118, 10);
        vppLbl_ = makeStatLabel(0x00FFFF, 245, 10, "vpp", 205, 10);

        PinBadge badges[2] = {{"1", "GND", 0x696969}, {"5", "IN", 0xFF8C00}};
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#FFD700 ROW1#", 135, 210);
        row_hint(lv_scr_act(), "#FFD700 0.55v/Div#", 210, 211);
    }

    void onExit() override {
        hal::adc::stop();  /* 重置采样缓冲 */
    }

    void onLoop(uint32_t now_ms) override {
        (void)now_ms;   // 采样按帧推进，不按时间
        /* 采样每帧都做（保证时间轴均匀），但**画图每 kDrawEveryNFrames 帧才做一次**。
         *
         * 实机实测（ESP32-S3 + ST7789 @40MHz）：
         *   chart 全重绘 269x165 = 44k 像素 → SPI 18.8ms + LVGL 画图 19.6ms
         *   = 38.4ms/帧，只有 24fps —— 唯一真正卡的界面。
         * 其中 SPI 18.8ms 是 40MHz 总线的硬成本（80MHz 配置达不到），
         * 只能靠「少画几次」来摊薄。
         *
         * 节流到每 2 帧画一次：波形刷新率 21Hz（视觉足够），
         * 整机帧率翻倍到约 42fps，其他界面完全不受影响。 */
        static uint8_t frameSkip = 0;

        hal::adc::poll_batch(hal::pins::ADC_PIN_B, kBatchSamples);

        if (++frameSkip < kDrawEveryNFrames) {
            /* 本帧只采样不画图：让出时间给其他任务/维护帧率 */
            return;
        }
        frameSkip = 0;

        uint16_t buf[kChartPoints];
        int got = hal::adc::fetch(buf, kChartPoints);

        if (got <= 0) {
            /* 一帧都没采到：保持上一帧的波形，不做任何改动（省 CPU） */
            return;
        }

        /* 统计用整数码值，换算交给 domain::adc_to_volts（含 [0,3.3] 钳位）；
         * 不要在 App 里各自除 4095 再乘 3.3 —— 那是两处系数漂移的源头。 */
        uint16_t maxCode = 0;
        uint16_t minCode = domain::kAdcFullScale;
        for (int i = 0; i < got; i++) {
            lv_chart_set_next_value(chart_, ser_, buf[i]);
            if (buf[i] > maxCode) maxCode = buf[i];
            if (buf[i] < minCode) minCode = buf[i];
        }

        float vmax = domain::adc_to_volts(maxCode);
        float vmin = domain::adc_to_volts(minCode);
        char text[12];
        snprintf(text, sizeof(text), "%0.2f", vmax); lv_label_set_text(maxLbl_, text);
        snprintf(text, sizeof(text), "%0.2f", vmin); lv_label_set_text(minLbl_, text);
        snprintf(text, sizeof(text), "%0.2f", vmax - vmin); lv_label_set_text(vppLbl_, text);
    }

private:
public:
    /* 单例访问：工厂函数 dsoapp_app() 也走这里，保证 onEnter 与事件回调操作的是同一个对象 */
    static DsoApp& instance() { static DsoApp app; return app; }

private:

    lv_obj_t* makeStatLabel(uint32_t color, int valX, int valY, const char* name, int nameX, int nameY) {
        lv_obj_t* nameLbl = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_color(nameLbl, lv_color_hex(color), 0);
        lv_obj_set_style_text_font(nameLbl, &lv_font_montserrat_20, 0);
        lv_obj_set_pos(nameLbl, nameX, nameY);
        lv_label_set_text(nameLbl, name);

        lv_obj_t* valLbl = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_color(valLbl, lv_color_hex(color), 0);
        lv_obj_set_style_text_font(valLbl, &lv_font_montserrat_20, 0);
        lv_obj_set_pos(valLbl, valX, valY);
        lv_label_set_text(valLbl, "-");
        return valLbl;
    }

    lv_obj_t* chart_ = nullptr;
    lv_chart_series_t* ser_ = nullptr;
    lv_obj_t* maxLbl_ = nullptr;
    lv_obj_t* minLbl_ = nullptr;
    lv_obj_t* vppLbl_ = nullptr;
};

} // namespace

App& dso_app() { return DsoApp::instance(); }
