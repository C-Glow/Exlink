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

namespace {

constexpr int kChartPoints   = 64;      ///< 图表显示点数
constexpr int kBatchSamples  = 32;      ///< 每两帧取满图表 64 点，统计与显示使用同一批样本
constexpr int kDrawEveryNFrames = 2;    ///< 隔帧重绘：整屏重绘约 38ms，隔帧后整机约 42fps

class DsoApp : public App {
public:
    const char* name() const override { return "Simple DSO"; }

    void onEnter() override {
        ui::apply_screen(lv_scr_act());

        // 启动采样会话并重置环形缓冲。
        hal::adc::start(hal::pins::ADC_PIN_B, 0);
        // 采样率与引脚是波形异常时的首要排查点。
        hal::log::info("DSO", "adc polled batch=%d/frame, pin=%d", kBatchSamples,
                       static_cast<int>(hal::pins::ADC_PIN_B));

        chart_ = lv_chart_create(lv_scr_act());
        lv_obj_set_size(chart_, 258, 165);
        // y=34 避开上方结束于 y=32 的统计标签；底部 199 让开 y=205 的徽章。
        lv_obj_set_pos(chart_, 26, 34);
        ui::style_chart(chart_);
        lv_chart_set_point_count(chart_, kChartPoints);
        lv_chart_set_div_line_count(chart_, 7, 11);
        lv_chart_set_axis_tick(chart_, LV_CHART_AXIS_PRIMARY_Y, 4, 2, 7, 2, false, 30);
        lv_chart_set_range(chart_, LV_CHART_AXIS_PRIMARY_Y, 0, 4095);
        lv_obj_set_style_width(chart_, 0, LV_PART_INDICATOR);
        lv_obj_set_style_height(chart_, 0, LV_PART_INDICATOR);
        lv_chart_set_update_mode(chart_, LV_CHART_UPDATE_MODE_SHIFT);
        ser_ = lv_chart_add_series(chart_, lv_color_hex(ui::color::kAccent), LV_CHART_AXIS_PRIMARY_Y);

        // 直接挂在屏幕上按绝对坐标排布：flex 容器会在每次数值刷新时重排整行并扩大重绘区。
        maxLbl_ = makeStatLabel(ui::color::kWarning, "max", 26, 71, 10);
        minLbl_ = makeStatLabel(ui::color::kSuccess, "min", 115, 156, 10);
        vppLbl_ = makeStatLabel(ui::color::kAccent2, "vpp", 201, 240, 10);

        PinBadge badges[2] = {{"1", "GND", ui::pin_color::kGround}, {"5", "IN", ui::pin_color::kUart}};
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#9FB2CC ROW1#", 130, 210);
        // 底部空间只够一组主提示的字号；量程说明缩小并右对齐到 284 安全线，避免与 ROW1 粘连。
        lv_obj_t* scaleHint = lv_label_create(lv_scr_act());
        lv_label_set_text(scaleHint, "0.55v/Div");
        lv_obj_set_style_text_color(scaleHint, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_style_text_font(scaleHint, &lv_font_montserrat_16, 0);
        lv_obj_align(scaleHint, LV_ALIGN_TOP_RIGHT, -36, 213);
    }

    void onExit() override {
        hal::adc::stop();
    }

    void onLoop(uint32_t now_ms) override {
        (void)now_ms;   // 采样按帧推进
        // 采样每帧都做以保证时间轴均匀，画图隔帧执行以摊薄整屏重绘的 38ms 开销。
        static uint8_t frameSkip = 0;

        hal::adc::poll_batch(hal::pins::ADC_PIN_B, kBatchSamples);

        if (++frameSkip < kDrawEveryNFrames) {
            return;
        }
        frameSkip = 0;

        uint16_t buf[kChartPoints];
        int got = hal::adc::fetch(buf, kChartPoints);

        if (got <= 0) {
            // 没有新数据时保留上一帧波形。
            return;
        }

        // 统计用原始码值，单位换算统一交给 domain::adc_to_volts()，避免系数分散导致漂移。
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
    // 单例访问：onEnter 与事件回调操作同一个对象。
    static DsoApp& instance() { static DsoApp app; return app; }

private:
    lv_obj_t* makeStatLabel(uint32_t color, const char* name, int nameX, int valX, int y) {
        lv_obj_t* nameLbl = lv_label_create(lv_scr_act());
        // 名称弱化、数值着色，一眼区分指标名与读数。
        lv_obj_set_style_text_color(nameLbl, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_style_text_font(nameLbl, &lv_font_montserrat_18, 0);
        lv_obj_set_pos(nameLbl, nameX, y);
        lv_label_set_text(nameLbl, name);

        lv_obj_t* valLbl = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_color(valLbl, lv_color_hex(color), 0);
        lv_obj_set_style_text_font(valLbl, &lv_font_montserrat_18, 0);
        lv_obj_set_pos(valLbl, valX, y);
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
