#include "tool_apps.h"
#include <Arduino.h>
#include <Wire.h>
#include <stdio.h>
#include "driver/pcnt.h"
#include "../app_manager.h"
#include "../services/ble_uart_service.h"
#include "hal/display.h"
#include "hal/pins.h"
#include "hal/adc_stream.h"
#include "ui/ui_common.h"
#include "ui.h" // 图片资源声明（main_png.c 定义，C 链接）
using ui_common::pinBadge;
using ui_common::PinBadge;
using ui_common::rowHint;

// ============================================================
// PWM 输出 App（原 pwm_init / pwm_task / pwm_flag）
// ============================================================
namespace {

class PwmApp : public App {
public:
    const char* name() const override { return "PWM OUT"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        lv_obj_t* img = lv_img_create(lv_scr_act());
        lv_img_set_src(img, &pwmint_png);
        lv_obj_set_pos(img, 60, 110);

        PinBadge badges[2] = {{"1", "GND", 0x696969}, {"6", "PWM", 0x8B0000}};
        pinBadge(lv_scr_act(), 26, 205, badges[0], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 76, 205, badges[1], ui_common::kBadgeFlat);
        rowHint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

        freTa_ = makeTextarea("0-100K", 92, 10);
        dutyTa_ = makeTextarea("0-100", 92, 60);
        makeLabel("#FFD700 FRE#", 30, 20);
        makeLabel("#87CEFA DUTY#", 30, 70);
        makeLabel("#FFD700 Hz#", 200, 20);
        makeLabel("#87CEFA %#", 200, 65);

        freKb_ = makeKeyboard(freTa_);
        dutyKb_ = makeKeyboard(dutyTa_);

        lv_obj_add_event_cb(freTa_, showFreKb_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(dutyTa_, showDutyKb_cb, LV_EVENT_CLICKED, NULL);

        static lv_style_t btnStyle;
        lv_style_init(&btnStyle);
        lv_style_set_bg_color(&btnStyle, lv_color_hex(0xFF0000));
        lv_style_set_border_color(&btnStyle, lv_color_hex(0x000000));
        lv_style_set_border_width(&btnStyle, 2);

        pwmBtn_ = lv_btn_create(lv_scr_act());
        lv_obj_add_style(pwmBtn_, &btnStyle, 0);
        lv_obj_set_size(pwmBtn_, 69, 50);
        lv_obj_set_pos(pwmBtn_, 230, 30);
        lv_obj_add_event_cb(pwmBtn_, toggle_cb, LV_EVENT_CLICKED, NULL);
        btnLbl_ = lv_label_create(pwmBtn_);
        lv_obj_set_style_text_color(btnLbl_, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(btnLbl_);
        lv_label_set_text(btnLbl_, "OPEN");
        lv_obj_set_style_text_font(btnLbl_, &lv_font_montserrat_20, 0);
    }

    void onExit() override {
        running_ = false;
        ledcWriteChannel(hal::pins::PWM_CH, 0); // 离开界面立即停输出
    }

    void onLoop() override {
        if (!running_) {
            if (applied_ || newDuty_ != 0) {
                newFreq_ = 0; newDuty_ = 0;
                ledcWriteChannel(hal::pins::PWM_CH, 0);
                applied_ = false;
            }
            return;
        }
        int freq = atoi(lv_textarea_get_text(freTa_));
        int duty = constrain(atoi(lv_textarea_get_text(dutyTa_)), 0, 100);
        duty = map(duty, 0, 100, 0, 255);
        if (freq != newFreq_ || duty != newDuty_) {
            ledcAttachChannel(hal::pins::PWM_PIN, freq, hal::pins::PWM_RES, hal::pins::PWM_CH);
            ledcWriteChannel(hal::pins::PWM_CH, duty);
            newFreq_ = freq; newDuty_ = duty; applied_ = true;
        }
    }

private:
    lv_obj_t* makeTextarea(const char* placeholder, int x, int y) {
        lv_obj_t* ta = lv_textarea_create(lv_scr_act());
        lv_textarea_set_placeholder_text(ta, placeholder);
        lv_obj_set_style_text_font(ta, &lv_font_montserrat_20, LV_PART_MAIN);
        lv_textarea_set_one_line(ta, true);
        lv_obj_set_size(ta, 100, 45);
        lv_obj_set_pos(ta, x, y);
        return ta;
    }

    lv_obj_t* makeKeyboard(lv_obj_t* ta) {
        lv_obj_t* kb = lv_keyboard_create(lv_scr_act());
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
        lv_keyboard_set_textarea(kb, ta);
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(kb, kbHide_cb, LV_EVENT_VALUE_CHANGED, NULL);
        return kb;
    }

    void makeLabel(const char* text, int x, int y) {
        lv_obj_t* lbl = lv_label_create(lv_scr_act());
        lv_label_set_text(lbl, text);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
        lv_obj_set_pos(lbl, x, y);
        lv_label_set_recolor(lbl, true);
    }

public:
    /* 单例访问：工厂函数 pwmapp_app() 也走这里，保证 onEnter 与事件回调操作的是同一个对象 */
    static PwmApp& instance() { static PwmApp app; return app; }

private:

    static void showFreKb_cb(lv_event_t*) {
        lv_obj_clear_flag(instance().freKb_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(instance().dutyKb_, LV_OBJ_FLAG_HIDDEN);
    }
    static void showDutyKb_cb(lv_event_t*) {
        lv_obj_clear_flag(instance().dutyKb_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(instance().freKb_, LV_OBJ_FLAG_HIDDEN);
    }
    static void kbHide_cb(lv_event_t* e) { // 点键盘图标收起（原 clear_keyboard_event_handler）
        if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
        lv_obj_t* target = lv_event_get_target(e);
        uint16_t id = lv_btnmatrix_get_selected_btn(target);
        const char* txt = lv_btnmatrix_get_btn_text(target, id);
        if (txt && strcmp(txt, LV_SYMBOL_KEYBOARD) == 0) {
            lv_obj_add_flag(instance().freKb_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(instance().dutyKb_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    static void toggle_cb(lv_event_t*) { // 原 pwm_btn_event_cb
        instance().running_ = !instance().running_;
        lv_label_set_text(instance().btnLbl_, instance().running_ ? "CLOSE" : "OPEN");
    }

    lv_obj_t* freTa_ = nullptr;
    lv_obj_t* dutyTa_ = nullptr;
    lv_obj_t* freKb_ = nullptr;
    lv_obj_t* dutyKb_ = nullptr;
    lv_obj_t* pwmBtn_ = nullptr;
    lv_obj_t* btnLbl_ = nullptr;
    bool running_ = false;
    bool applied_ = false;
    int newFreq_ = 0, newDuty_ = 0;
};

} // namespace

App& pwm_app() { return PwmApp::instance(); }

// ============================================================
// UART Helper App（原 uarthelper_init / uart_helper_task / uart_helper_flag）
// ============================================================
namespace {

class UartApp : public App {
public:
    const char* name() const override { return "UART"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        PinBadge badges[3] = {
            {"1", "GND", 0x696969},
            {"12", "RX", 0xFFA500},
            {"13", "TX", 0xFFA500},
        };
        pinBadge(lv_scr_act(), 26, 205, badges[0], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 76, 205, badges[1], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 126, 205, badges[2], ui_common::kBadgeFlat);
        rowHint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "#00FF7F UART#");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(title, 35, 32);
        lv_label_set_recolor(title, true);

        lv_obj_t* baudLbl = lv_label_create(lv_scr_act());
        lv_label_set_text(baudLbl, "#00FFFF baudRate#");
        lv_obj_set_style_text_font(baudLbl, &lv_font_montserrat_18, 0);
        lv_obj_set_pos(baudLbl, 190, 5);
        lv_label_set_recolor(baudLbl, true);

        area_ = lv_textarea_create(lv_scr_act());
        lv_obj_set_size(area_, 269, 126);
        lv_obj_set_pos(area_, 26, 75);
        lv_textarea_set_placeholder_text(area_, "Use '\\n' as the end of the usart information");

        baudList_ = lv_dropdown_create(lv_scr_act());
        lv_obj_set_size(baudList_, 105, 40);
        lv_obj_set_pos(baudList_, 190, 30);
        lv_dropdown_set_options(baudList_,
            "1200\n2400\n4800\n9600\n19200\n43000\n76800\n115200\n128000\n230400\n256000\n460800\n921600");
        lv_dropdown_set_selected(baudList_, 7);

        static lv_style_t btnStyle;
        lv_style_init(&btnStyle);
        lv_style_set_bg_color(&btnStyle, lv_color_hex(0xFF0000));
        lv_style_set_border_color(&btnStyle, lv_color_hex(0x000000));
        lv_style_set_border_width(&btnStyle, 2);

        openBtn_ = lv_btn_create(lv_scr_act());
        lv_obj_add_style(openBtn_, &btnStyle, 0);
        lv_obj_set_size(openBtn_, 65, 52);
        lv_obj_set_pos(openBtn_, 120, 20);
        lv_obj_add_event_cb(openBtn_, toggle_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_t* lbl = lv_label_create(openBtn_);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(lbl);
        lv_label_set_text(lbl, "OPEN");
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    }

    void onLoop() override {
        if (!running_) return;
        // 原 uart_helper_task：串口数据回显到 textarea
        while (Serial.available() > 0) {
            String line = Serial.readStringUntil('\n');
            lv_textarea_add_text(area_, line.c_str());
            lv_textarea_add_text(area_, "\n");
        }
    }

private:
public:
    /* 单例访问：工厂函数 uartapp_app() 也走这里，保证 onEnter 与事件回调操作的是同一个对象 */
    static UartApp& instance() { static UartApp app; return app; }

private:

    static void toggle_cb(lv_event_t*) { // 原 uart_btn_event_cb
        instance().running_ = !instance().running_;
        lv_obj_set_style_bg_color(instance().openBtn_,
            lv_color_hex(instance().running_ ? 0x00FF7F : 0xFF0000), 0);
    }

    lv_obj_t* area_ = nullptr;
    lv_obj_t* baudList_ = nullptr;
    lv_obj_t* openBtn_ = nullptr;
    bool running_ = false;
};

} // namespace

App& uart_app() { return UartApp::instance(); }

// ============================================================
// I2C 扫描 App（原 i2c_init / i2cscan_task / i2cscan_flag）
// ============================================================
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
        pinBadge(lv_scr_act(), 26, 205, badges[0], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 76, 205, badges[1], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 126, 205, badges[2], ui_common::kBadgeFlat);
        rowHint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "#00FFFF I2C Device#");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(title, 35, 26);
        lv_label_set_recolor(title, true);

        area_ = lv_textarea_create(lv_scr_act());
        lv_obj_set_size(area_, 269, 120);
        lv_obj_set_pos(area_, 26, 75);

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

private:
public:
    /* 单例访问：工厂函数 i2capp_app() 也走这里，保证 onEnter 与事件回调操作的是同一个对象 */
    static I2cApp& instance() { static I2cApp app; return app; }

private:

    static void scan_cb(lv_event_t*) { instance().scan(); }

    void scan() { // 原 i2cscan_task 主体，改为同步执行
        lv_textarea_add_text(area_, "Scanning...\n");
        int found = 0;
        for (byte addr = 1; addr < 127; addr++) {
            Wire1.begin(6, 7);
            Wire1.beginTransmission(addr);
            byte error = Wire1.endTransmission();
            char buf[24];
            if (error == 0) {
                lv_textarea_add_text(area_, "I2C device address 0x");
                if (addr < 16) lv_textarea_add_text(area_, "0");
                snprintf(buf, sizeof(buf), "%X\n", addr);
                lv_textarea_add_text(area_, buf);
                found++;
            } else if (error == 4) {
                lv_textarea_add_text(area_, "Unknown error at address 0x");
                if (addr < 16) lv_textarea_add_text(area_, "0");
                snprintf(buf, sizeof(buf), "%X\n", addr);
                lv_textarea_add_text(area_, buf);
            }
        }
        lv_textarea_add_text(area_, found == 0 ? "No I2C devices found" : "done\n");
    }

    lv_obj_t* area_ = nullptr;
    lv_obj_t* scanBtn_ = nullptr;
};

} // namespace

App& i2c_app() { return I2cApp::instance(); }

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
        pinBadge(lv_scr_act(), 26, 205, badges[0], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 76, 205, badges[1], ui_common::kBadgeFlat);
        rowHint(lv_scr_act(), "#FFD700 ROW1#", 135, 210);
        rowHint(lv_scr_act(), "#FFD700 0.55v/Div#", 210, 211);
    }

    void onExit() override {
        hal::adc::stop();  /* 重置采样缓冲 */
    }

    void onLoop() override {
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

        /* 注意：maxValue/minValue 必须是 float（或算时显式转 float），
         * 否则 maxValue/4095 是整数除法，1234/4095 会得到 0，
         * 三个统计值会恒为 0.00。 */
        float maxValue = 0;
        float minValue = 4095;
        for (int i = 0; i < got; i++) {
            lv_chart_set_next_value(chart_, ser_, buf[i]);
            if (buf[i] > maxValue) maxValue = buf[i];
            if (buf[i] < minValue) minValue = buf[i];
        }

        float vmax = maxValue / 4095.0f * 3.3f;
        float vmin = minValue / 4095.0f * 3.3f;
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

// ============================================================
// 频率计 App（原 FREcount_init / FREcount_task / FREcount_flag）
// ============================================================
namespace {

constexpr pcnt_unit_t kPcntUnit = PCNT_UNIT_0;
constexpr long kFreqIntervalMs = 125;

class FreqApp : public App {
public:
    const char* name() const override { return "FRE Count"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        PinBadge badges[2] = {{"1", "GND", 0x696969}, {"6", "IN", 0x8B0000}};
        pinBadge(lv_scr_act(), 26, 205, badges[0], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 76, 205, badges[1], ui_common::kBadgeFlat);
        rowHint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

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

        startPcnt();
        lastReadMs_ = millis();
    }

    void onExit() override {
        pcnt_counter_pause(kPcntUnit); // 离开界面停止计数
    }

    void onLoop() override { // 原 FREcount_task flag==2 分支
        int16_t count;
        pcnt_get_counter_value(kPcntUnit, &count);
        unsigned long now = millis();
        if (now - lastReadMs_ >= kFreqIntervalMs) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", count * 8);
            lv_label_set_text(freqLbl_, buf);
            pcnt_counter_clear(kPcntUnit);
            lastReadMs_ = now;
        }
    }

private:
public:
    /* 单例访问：工厂函数 freqapp_app() 也走这里，保证 onEnter 与事件回调操作的是同一个对象 */
    static FreqApp& instance() { static FreqApp app; return app; }

private:

    void startPcnt() { // 原 FREcount_task flag==1 分支
        pcnt_config_t cfg = {
            .pulse_gpio_num = hal::pins::PWM_PIN, // 5 脚输入
            .ctrl_gpio_num = PCNT_PIN_NOT_USED,
            .lctrl_mode = PCNT_MODE_KEEP,
            .hctrl_mode = PCNT_MODE_KEEP,
            .pos_mode = PCNT_COUNT_INC,
            .neg_mode = PCNT_COUNT_DIS,
            .unit = kPcntUnit,
            .channel = PCNT_CHANNEL_0,
        };
        pcnt_unit_config(&cfg);
        pcnt_counter_clear(kPcntUnit);
    }

    lv_obj_t* freqLbl_ = nullptr;
    unsigned long lastReadMs_ = 0;
};

} // namespace

App& freq_app() { return FreqApp::instance(); }

// ============================================================
// BLE 无线串口 App（原 wirelessuart_init / BluetoothSerial_task）
// BLE 服务本体在 ble_uart_service（常驻），本 App 只做配置 UI
// ============================================================
namespace {

class WirelessApp : public App {
public:
    const char* name() const override { return "BLE UART"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        PinBadge badges[3] = {
            {"1", "GND", 0x696969},
            {"12", "RX", 0xFFA500},
            {"13", "TX", 0xFFA500},
        };
        pinBadge(lv_scr_act(), 26, 205, badges[0], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 76, 205, badges[1], ui_common::kBadgeFlat);
        pinBadge(lv_scr_act(), 126, 205, badges[2], ui_common::kBadgeFlat);
        rowHint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_color(title, lv_color_hex(0x1E90FF), 0);
        lv_label_set_text(title, LV_SYMBOL_BLUETOOTH "BLE");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(title, 26, 32);

        lv_obj_t* baudLbl = lv_label_create(lv_scr_act());
        lv_label_set_text(baudLbl, "#00FFFF baudRate#");
        lv_obj_set_style_text_font(baudLbl, &lv_font_montserrat_18, 0);
        lv_obj_set_pos(baudLbl, 190, 5);
        lv_label_set_recolor(baudLbl, true);

        baudList_ = lv_dropdown_create(lv_scr_act());
        lv_obj_set_size(baudList_, 105, 40);
        lv_obj_set_pos(baudList_, 190, 30);
        lv_dropdown_set_options(baudList_,
            "1200\n2400\n4800\n9600\n19200\n43000\n76800\n115200\n128000\n230400\n256000\n460800\n921600");
        lv_dropdown_set_selected(baudList_, 7);
        lv_obj_add_event_cb(baudList_, baudChanged_cb, LV_EVENT_VALUE_CHANGED, NULL);

        area_ = lv_textarea_create(lv_scr_act());
        lv_obj_set_size(area_, 269, 120);
        lv_obj_set_pos(area_, 26, 75);
        lv_textarea_set_placeholder_text(area_, "Use '\\n' as the end of the usart information");

        // 服务收到的数据 → 显示
        ble_uart_service().setTextSink(sink_cb);
    }

    void onExit() override {
        ble_uart_service().setTextSink(nullptr); // 防悬空
    }

private:
public:
    /* 单例访问：工厂函数 wirelessapp_app() 也走这里，保证 onEnter 与事件回调操作的是同一个对象 */
    static WirelessApp& instance() { static WirelessApp app; return app; }

private:

    static void sink_cb(const char* text) {
        lv_textarea_add_text(instance().area_, text);
        lv_textarea_add_text(instance().area_, "\n");
    }

    static void baudChanged_cb(lv_event_t* e) { // 下拉框直接驱动服务
        lv_obj_t* dd = lv_event_get_target(e);
        char buf[12];
        lv_dropdown_get_selected_str(dd, buf, sizeof(buf));
        ble_uart_service().setBaud(atol(buf));
    }

    lv_obj_t* area_ = nullptr;
    lv_obj_t* baudList_ = nullptr;
};

} // namespace

App& wireless_app() { return WirelessApp::instance(); }
