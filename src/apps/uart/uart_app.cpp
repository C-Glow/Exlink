#include "uart_app.h"

#include <Arduino.h>
#include <new>
#include <string.h>

#include "hal/serial.h"
#include "services/serial_router.h"
#include "ui/ui.h"

using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

namespace {

constexpr uint32_t kBauds[] = {
    1200, 2400, 4800, 9600, 19200, 38400, 76800, 115200,
    128000, 230400, 256000, 460800, 921600,
};

class UartApp : public App {
public:
    const char* name() const override { return "UART"; }

    void onEnter() override {
        ui::apply_screen(lv_scr_act());

        PinBadge badges[3] = {
            {"1", "GND", ui::pin_color::kGround},
            {"12", "RX", ui::pin_color::kUart},
            {"13", "TX", ui::pin_color::kUart},
        };
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 126, 205, badges[2], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#9FB2CC ROW1#", 200, 210);

        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "UART");
        lv_obj_set_style_text_color(title, lv_color_hex(ui::color::kText), 0);
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(title, 35, 32);

        lv_obj_t* baudLbl = lv_label_create(lv_scr_act());
        lv_label_set_text(baudLbl, "baudRate");
        lv_obj_set_style_text_color(baudLbl, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_style_text_font(baudLbl, &lv_font_montserrat_18, 0);
        lv_obj_set_pos(baudLbl, 190, 5);

        area_ = lv_textarea_create(lv_scr_act());
        lv_obj_set_size(area_, 258, 86);
        lv_obj_set_pos(area_, 26, 75);
        lv_textarea_set_placeholder_text(area_, "Use '\\n' as the end of the usart information");
        ui::style_textarea(area_);

        inTa_ = lv_textarea_create(lv_scr_act());
        lv_obj_set_size(inTa_, 200, 36);
        lv_obj_set_pos(inTa_, 26, 165);
        lv_textarea_set_one_line(inTa_, true);
        lv_textarea_set_max_length(inTa_, 64);
        lv_textarea_set_placeholder_text(inTa_, "Send...");
        lv_obj_set_style_text_font(inTa_, &lv_font_montserrat_16, 0);
        ui::style_textarea(inTa_);
        lv_obj_add_event_cb(inTa_, showKb_cb, LV_EVENT_CLICKED, this);

        // 键盘改为首次点击输入框时再创建，避免每次进入页面都构建整块键盘。
        kb_ = nullptr;

        lv_obj_t* sendBtn = ui::make_button(lv_scr_act(), "SEND", &lv_font_montserrat_16, 52, 36);
        lv_obj_set_pos(sendBtn, 232, 165);
        lv_obj_add_event_cb(sendBtn, send_cb, LV_EVENT_CLICKED, this);

        baudList_ = lv_dropdown_create(lv_scr_act());
        lv_obj_set_size(baudList_, 94, 40);
        lv_obj_set_pos(baudList_, 190, 30);
        lv_dropdown_set_options(baudList_,
            "1200\n2400\n4800\n9600\n19200\n38400\n76800\n115200\n128000\n230400\n256000\n460800\n921600");
        uint16_t sel = 7;
        for (uint16_t i = 0; i < sizeof(kBauds) / sizeof(kBauds[0]); i++) {
            if (kBauds[i] == baud_) { sel = i; break; }
        }
        lv_dropdown_set_selected(baudList_, sel);
        lv_obj_add_event_cb(baudList_, baudChanged_cb, LV_EVENT_VALUE_CHANGED, this);
        ui::style_dropdown(baudList_);

        openBtn_ = ui::make_button(lv_scr_act(), "OPEN", &lv_font_montserrat_18, 70, 52);
        lv_obj_set_pos(openBtn_, 118, 20);
        lv_obj_add_event_cb(openBtn_, toggle_cb, LV_EVENT_CLICKED, this);
        btnLbl_ = lv_obj_get_child(openBtn_, 0);
        updateBtn();
    }

    void onExit() override {
        if (running_) {
            services::serial_router_release(services::SerialConsumer::UartTool);
            running_ = false;
        }
        // 键盘是屏幕子对象，随界面清理一起销毁；清掉别名，避免下次进入误用悬空指针。
        kb_ = nullptr;
    }

    void onLoop(uint32_t now_ms) override {
        (void)now_ms;
        if (!running_) return;
        // 消费权由 serial_router 仲裁，BLE 桥接占用时不读取串口。
        if (!services::serial_router_owns(services::SerialConsumer::UartTool)) return;

        // 每帧最多取一行；read_line 跨帧保留半行，避免数据涌入时吃光整帧预算。
        char line[96];
        if (hal::serial::read_line(line, sizeof(line)) == 0) return;
        lv_textarea_add_text(area_, line);
        lv_textarea_add_text(area_, "\n");
    }

private:
    static void toggle_cb(lv_event_t* e) {
        UartApp* self = static_cast<UartApp*>(lv_event_get_user_data(e));
        if (!self) return;
        self->running_ = !self->running_;
        // 打开时才申请串口消费权，关闭即交还，避免多个界面同时争抢 UART。
        if (self->running_) {
            services::serial_router_claim(services::SerialConsumer::UartTool);
            hal::serial::begin(self->baud_);
        } else {
            services::serial_router_release(services::SerialConsumer::UartTool);
        }
        self->updateBtn();
    }

    void updateBtn() {
        ui::set_button_kind(openBtn_, running_ ? ui::ButtonKind::kSuccess : ui::ButtonKind::kPrimary);
        lv_label_set_text(btnLbl_, running_ ? "CLOSE" : "OPEN");
    }

    static void baudChanged_cb(lv_event_t* e) {
        UartApp* self = static_cast<UartApp*>(lv_event_get_user_data(e));
        if (!self) return;
        char buf[12];
        lv_dropdown_get_selected_str(lv_event_get_target(e), buf, sizeof(buf));
        self->baud_ = (uint32_t)atol(buf);
        if (self->running_ && services::serial_router_owns(services::SerialConsumer::UartTool)) {
            hal::serial::begin(self->baud_);
        }
    }

    static void showKb_cb(lv_event_t* e) {
        UartApp* self = static_cast<UartApp*>(lv_event_get_user_data(e));
        if (!self) return;
        if (!self->kb_) {
            self->kb_ = lv_keyboard_create(lv_scr_act());
            ui::style_keyboard(self->kb_);
            lv_keyboard_set_textarea(self->kb_, self->inTa_);
            lv_obj_add_event_cb(self->kb_, kb_cb, LV_EVENT_ALL, self);
        }
        lv_obj_clear_flag(self->kb_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(self->kb_);
    }

    static void kb_cb(lv_event_t* e) {
        UartApp* self = static_cast<UartApp*>(lv_event_get_user_data(e));
        if (!self) return;
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY) {
            self->sendLine();
        } else if (code == LV_EVENT_CANCEL) {
            lv_obj_add_flag(self->kb_, LV_OBJ_FLAG_HIDDEN);
        } else if (code == LV_EVENT_VALUE_CHANGED) {
            lv_obj_t* target = lv_event_get_target(e);
            uint16_t id = lv_btnmatrix_get_selected_btn(target);
            const char* txt = lv_btnmatrix_get_btn_text(target, id);
            if (txt && strcmp(txt, LV_SYMBOL_KEYBOARD) == 0) {
                lv_obj_add_flag(self->kb_, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    static void send_cb(lv_event_t* e) {
        auto* self = static_cast<UartApp*>(lv_event_get_user_data(e));
        if (self) self->sendLine();
    }

    void sendLine() {
        if (kb_) lv_obj_add_flag(kb_, LV_OBJ_FLAG_HIDDEN);
        if (!running_ || !services::serial_router_owns(services::SerialConsumer::UartTool)) return;
        const char* text = lv_textarea_get_text(inTa_);
        if (!text || !text[0]) return;
        char buf[68];
        size_t n = strlen(text);
        if (n > 64) n = 64;
        memcpy(buf, text, n);
        buf[n++] = '\n';
        hal::serial::write((const uint8_t*)buf, n);
        lv_textarea_add_text(area_, "> ");
        buf[n - 1] = '\0';
        lv_textarea_add_text(area_, buf);
        lv_textarea_add_text(area_, "\n");
        lv_textarea_set_text(inTa_, "");
    }

    lv_obj_t* area_ = nullptr;
    lv_obj_t* inTa_ = nullptr;
    lv_obj_t* kb_ = nullptr;
    lv_obj_t* baudList_ = nullptr;
    lv_obj_t* openBtn_ = nullptr;
    lv_obj_t* btnLbl_ = nullptr;
    uint32_t baud_ = 115200;
    bool running_ = false;
};

} // namespace

App* uart_create() { return new (std::nothrow) UartApp; }
