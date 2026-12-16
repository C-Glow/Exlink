#include "uart_app.h"

#include <Arduino.h>

#include "hal/serial.h"
#include "services/serial_router.h"
#include "ui/ui.h"

using ui::pin_badge;
using ui::PinBadge;
using ui::row_hint;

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
            hal::serial::begin(115200);
        } else {
            services::serial_router_release(services::SerialConsumer::UartTool);
        }
        lv_obj_set_style_bg_color(self.openBtn_,
            lv_color_hex(self.running_ ? 0x00FF7F : 0xFF0000), 0);
    }

    lv_obj_t* area_ = nullptr;
    lv_obj_t* baudList_ = nullptr;
    lv_obj_t* openBtn_ = nullptr;
    bool running_ = false;
};

} // namespace

App& uart_app() { return UartApp::instance(); }
