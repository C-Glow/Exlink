#include "pwm_app.h"

#include <Arduino.h>
#include <new>

#include "drivers/pwm_out.h"
#include "hal/pins.h"
#include "ui/ui.h"
#include "assets/icons.h"   // 图片资源声明（images.c 定义，C 链接）

using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

namespace {

class PwmApp : public App {
public:
    const char* name() const override { return "PWM OUT"; }

    void onEnter() override {
        ui::apply_screen(lv_scr_act());

        lv_obj_t* img = lv_img_create(lv_scr_act());
        lv_img_set_src(img, &pwmint_png);
        lv_obj_set_pos(img, 60, 110);

        PinBadge badges[2] = {{"1", "GND", ui::pin_color::kGround}, {"6", "PWM", ui::pin_color::kControl}};
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#9FB2CC ROW1#", 200, 210);

        freTa_ = makeTextarea("0-100K", 88, 10);
        dutyTa_ = makeTextarea("0-100", 88, 60);
        makeLabel("#9FB2CC FRE#", 30, 20);
        makeLabel("#9FB2CC DUTY#", 30, 70);
        makeLabel("#38BDF8 Hz#", 186, 20);
        makeLabel("#A78BFA %#", 186, 65);

        freKb_ = makeKeyboard(freTa_);
        dutyKb_ = makeKeyboard(dutyTa_);

        lv_obj_add_event_cb(freTa_, showFreKb_cb, LV_EVENT_CLICKED, this);
        lv_obj_add_event_cb(dutyTa_, showDutyKb_cb, LV_EVENT_CLICKED, this);

        pwmBtn_ = ui::make_button(lv_scr_act(), "OPEN", &lv_font_montserrat_18, 68, 50);
        lv_obj_set_pos(pwmBtn_, 216, 30);
        lv_obj_add_event_cb(pwmBtn_, toggle_cb, LV_EVENT_CLICKED, this);
        btnLbl_ = lv_obj_get_child(pwmBtn_, 0);
    }

    void onExit() override {
        running_ = false;
        drivers::pwm_out::stop();   // 离开界面立即停输出
    }

    void onLoop(uint32_t now_ms) override {
        (void)now_ms;   // 参数变化驱动，不依赖时间
        if (!running_) {
            if (applied_ || newDuty_ != 0) {
                newFreq_ = 0; newDuty_ = 0;
                drivers::pwm_out::stop();
                applied_ = false;
            }
            return;
        }
        int freq = atoi(lv_textarea_get_text(freTa_));
        // 只在 App 端钳位到 0..100；驱动负责换算到 0..255，App 重复缩放会导致饱和。
        int duty = constrain(atoi(lv_textarea_get_text(dutyTa_)), 0, 100);
        if (freq != newFreq_ || duty != newDuty_) {
            // 仅频点变化时重配定时器，只改占空比走 set_duty；驱动处于停止态
            //（如占空比曾为 0）时 set_duty 无处生效，必须重新 start 才能恢复输出。
            bool ok;
            if (freq != newFreq_) ok = drivers::pwm_out::start((uint32_t)freq, (uint8_t)duty);
            else {
                ok = drivers::pwm_out::set_duty((uint8_t)duty);
                if (!ok) ok = drivers::pwm_out::start((uint32_t)freq, (uint8_t)duty);
            }
            // 参数非法时驱动不配置外设，这里停止输出并记下该组值，避免每帧重试。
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
        lv_obj_set_size(ta, 92, 45);
        lv_obj_set_pos(ta, x, y);
        ui::style_textarea(ta);
        return ta;
    }

    lv_obj_t* makeKeyboard(lv_obj_t* ta) {
        lv_obj_t* kb = lv_keyboard_create(lv_scr_act());
        ui::style_keyboard(kb);
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
        lv_keyboard_set_textarea(kb, ta);
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(kb, kbHide_cb, LV_EVENT_ALL, this);
        return kb;
    }

    void makeLabel(const char* text, int x, int y) {
        lv_obj_t* lbl = lv_label_create(lv_scr_act());
        lv_label_set_text(lbl, text);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
        lv_obj_set_pos(lbl, x, y);
        lv_label_set_recolor(lbl, true);
    }

private:
    static void showFreKb_cb(lv_event_t* e) {
        PwmApp* self = static_cast<PwmApp*>(lv_event_get_user_data(e));
        if (!self) return;
        lv_obj_clear_flag(self->freKb_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(self->dutyKb_, LV_OBJ_FLAG_HIDDEN);
    }
    static void showDutyKb_cb(lv_event_t* e) {
        PwmApp* self = static_cast<PwmApp*>(lv_event_get_user_data(e));
        if (!self) return;
        lv_obj_clear_flag(self->dutyKb_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(self->freKb_, LV_OBJ_FLAG_HIDDEN);
    }
    static void kbHide_cb(lv_event_t* e) {   // 键盘关闭、确认或取消时收起两块键盘
        PwmApp* self = static_cast<PwmApp*>(lv_event_get_user_data(e));
        if (!self) return;
        const lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
            lv_obj_add_flag(self->freKb_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(self->dutyKb_, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        if (code != LV_EVENT_VALUE_CHANGED) return;
        lv_obj_t* target = lv_event_get_target(e);
        uint16_t id = lv_btnmatrix_get_selected_btn(target);
        const char* txt = lv_btnmatrix_get_btn_text(target, id);
        if (txt && strcmp(txt, LV_SYMBOL_KEYBOARD) == 0) {
            lv_obj_add_flag(self->freKb_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(self->dutyKb_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    static void toggle_cb(lv_event_t* e) {
        PwmApp* self = static_cast<PwmApp*>(lv_event_get_user_data(e));
        if (!self) return;
        self->running_ = !self->running_;
        lv_label_set_text(self->btnLbl_, self->running_ ? "CLOSE" : "OPEN");
        ui::set_button_kind(self->pwmBtn_,
                            self->running_ ? ui::ButtonKind::kSuccess : ui::ButtonKind::kPrimary);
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

App* pwm_create() { return new (std::nothrow) PwmApp; }
