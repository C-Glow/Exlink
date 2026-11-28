#include "pwm_app.h"

#include <Arduino.h>

#include "drivers/pwm_out.h"
#include "hal/pins.h"
#include "ui/ui.h"
#include "assets/icons.h"   // 图片资源声明（images.c 定义，C 链接）

using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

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
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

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
        drivers::pwm_out::stop();   // 离开界面立即停输出
    }

    void onLoop(uint32_t now_ms) override {
        (void)now_ms;   // 参数变化驱动，不需要节流
        if (!running_) {
            if (applied_ || newDuty_ != 0) {
                newFreq_ = 0; newDuty_ = 0;
                drivers::pwm_out::stop();
                applied_ = false;
            }
            return;
        }
        int freq = atoi(lv_textarea_get_text(freTa_));
        /* 只在这里做 0..100 的输入钳位，百分比原样交给驱动换算成 0..255 的
         * 原始占空比——App 端再 map 一次会被驱动再换算一次，50% 直接饱和。 */
        int duty = constrain(atoi(lv_textarea_get_text(dutyTa_)), 0, 100);
        if (freq != newFreq_ || duty != newDuty_) {
            /* 频点变了才重配定时器；只改占空比走 set_duty。
             * 原来每帧都可能重配一次，输出会随输入抖动。 */
            bool ok;
            if (freq != newFreq_) ok = drivers::pwm_out::start((uint32_t)freq, (uint8_t)duty);
            else                  ok = drivers::pwm_out::set_duty((uint8_t)duty);
            /* 参数非法（频点超 LEDC 上限）时驱动不会配置外设，这里同步把输出
             * 归零，并记下这组值以免每帧重试同一个非法参数。 */
            if (!ok) drivers::pwm_out::stop();
            newFreq_ = freq; newDuty_ = duty; applied_ = ok;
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
