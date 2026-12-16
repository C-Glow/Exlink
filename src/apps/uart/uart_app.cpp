#include "uart_app.h"

#include <Arduino.h>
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
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

        PinBadge badges[3] = {
            {"1", "GND", 0x696969},
            {"12", "RX", 0xFFA500},
            {"13", "TX", 0xFFA500},
        };
        pin_badge(lv_scr_act(), 26, 205, badges[0], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 76, 205, badges[1], ui::kBadgeFlat);
        pin_badge(lv_scr_act(), 126, 205, badges[2], ui::kBadgeFlat);
        row_hint(lv_scr_act(), "#FFD700 ROW1#", 200, 210);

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
        lv_obj_set_size(area_, 269, 86);
        lv_obj_set_pos(area_, 26, 75);
        lv_textarea_set_placeholder_text(area_, "Use '\\n' as the end of the usart information");

        inTa_ = lv_textarea_create(lv_scr_act());
        lv_obj_set_size(inTa_, 210, 36);
        lv_obj_set_pos(inTa_, 26, 165);
        lv_textarea_set_one_line(inTa_, true);
        lv_textarea_set_max_length(inTa_, 64);
        lv_textarea_set_placeholder_text(inTa_, "Send...");
        lv_obj_set_style_text_font(inTa_, &lv_font_montserrat_16, 0);
        lv_obj_add_event_cb(inTa_, showKb_cb, LV_EVENT_CLICKED, NULL);

        // 键盘改为首次点击输入框时再创建，避免每次进入页面都构建整块键盘。
        kb_ = nullptr;

        static lv_style_t sendStyle;
        lv_style_init(&sendStyle);
        lv_style_set_bg_color(&sendStyle, lv_color_hex(0x1E90FF));
        lv_style_set_border_color(&sendStyle, lv_color_hex(0x000000));
        lv_style_set_border_width(&sendStyle, 2);
        lv_obj_t* sendBtn = lv_btn_create(lv_scr_act());
        lv_obj_add_style(sendBtn, &sendStyle, 0);
        lv_obj_set_size(sendBtn, 52, 36);
        lv_obj_set_pos(sendBtn, 241, 165);
        lv_obj_add_event_cb(sendBtn, send_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_t* sendLbl = lv_label_create(sendBtn);
        lv_obj_set_style_text_color(sendLbl, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(sendLbl);
        lv_label_set_text(sendLbl, "SEND");
        lv_obj_set_style_text_font(sendLbl, &lv_font_montserrat_16, 0);

        baudList_ = lv_dropdown_create(lv_scr_act());
        lv_obj_set_size(baudList_, 105, 40);
        lv_obj_set_pos(baudList_, 190, 30);
        lv_dropdown_set_options(baudList_,
            "1200\n2400\n4800\n9600\n19200\n38400\n76800\n115200\n128000\n230400\n256000\n460800\n921600");
        uint16_t sel = 7;
        for (uint16_t i = 0; i < sizeof(kBauds) / sizeof(kBauds[0]); i++) {
            if (kBauds[i] == baud_) { sel = i; break; }
        }
        lv_dropdown_set_selected(baudList_, sel);
        lv_obj_add_event_cb(baudList_, baudChanged_cb, LV_EVENT_VALUE_CHANGED, NULL);

        static lv_style_t btnStyle;
        lv_style_init(&btnStyle);
        lv_style_set_bg_color(&btnStyle, lv_color_hex(0xFF0000));
        lv_style_set_border_color(&btnStyle, lv_color_hex(0x000000));
        lv_style_set_border_width(&btnStyle, 2);

        openBtn_ = lv_btn_create(lv_scr_act());
        lv_obj_add_style(openBtn_, &btnStyle, 0);
        lv_obj_set_size(openBtn_, 70, 52);
        lv_obj_set_pos(openBtn_, 118, 20);
        lv_obj_add_event_cb(openBtn_, toggle_cb, LV_EVENT_CLICKED, NULL);
        btnLbl_ = lv_label_create(openBtn_);
        lv_obj_set_style_text_color(btnLbl_, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(btnLbl_);
        lv_label_set_text(btnLbl_, "OPEN");
        lv_obj_set_style_text_font(btnLbl_, &lv_font_montserrat_18, 0);
        updateBtn();
    }

    void onExit() override {
        if (running_) {
            services::serial_router_release(services::SerialConsumer::UartTool);
            running_ = false;
        }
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
public:
    // 单例访问：onEnter 与事件回调操作同一个对象。
    static UartApp& instance() { static UartApp app; return app; }

private:
    static void toggle_cb(lv_event_t*) {
        UartApp& self = instance();
        self.running_ = !self.running_;
        // 打开时才申请串口消费权，关闭即交还，避免多个界面同时争抢 UART。
        if (self.running_) {
            services::serial_router_claim(services::SerialConsumer::UartTool);
            hal::serial::begin(self.baud_);
        } else {
            services::serial_router_release(services::SerialConsumer::UartTool);
        }
        self.updateBtn();
    }

    void updateBtn() {
        lv_obj_set_style_bg_color(openBtn_, lv_color_hex(running_ ? 0x00FF7F : 0xFF0000), 0);
        lv_label_set_text(btnLbl_, running_ ? "CLOSE" : "OPEN");
    }

    static void baudChanged_cb(lv_event_t* e) {
        char buf[12];
        lv_dropdown_get_selected_str(lv_event_get_target(e), buf, sizeof(buf));
        UartApp& self = instance();
        self.baud_ = (uint32_t)atol(buf);
        if (self.running_ && services::serial_router_owns(services::SerialConsumer::UartTool)) {
            hal::serial::begin(self.baud_);
        }
    }

    static void showKb_cb(lv_event_t*) {
        UartApp& self = instance();
        if (!self.kb_) {
            self.kb_ = lv_keyboard_create(lv_scr_act());
            lv_keyboard_set_textarea(self.kb_, self.inTa_);
            lv_obj_add_event_cb(self.kb_, kb_cb, LV_EVENT_ALL, NULL);
        }
        lv_obj_clear_flag(self.kb_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(self.kb_);
    }

    static void kb_cb(lv_event_t* e) {
        UartApp& self = instance();
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY) {
            self.sendLine();
        } else if (code == LV_EVENT_CANCEL) {
            lv_obj_add_flag(self.kb_, LV_OBJ_FLAG_HIDDEN);
        } else if (code == LV_EVENT_VALUE_CHANGED) {
            lv_obj_t* target = lv_event_get_target(e);
            uint16_t id = lv_btnmatrix_get_selected_btn(target);
            const char* txt = lv_btnmatrix_get_btn_text(target, id);
            if (txt && strcmp(txt, LV_SYMBOL_KEYBOARD) == 0) {
                lv_obj_add_flag(self.kb_, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    static void send_cb(lv_event_t*) {
        instance().sendLine();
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

App& uart_app() { return UartApp::instance(); }
