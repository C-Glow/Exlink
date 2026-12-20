#include "wireless_app.h"

#include <Arduino.h>
#include <new>

#include "services/ble_uart.h"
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

class WirelessApp : public App {
public:
    const char* name() const override { return "BLE UART"; }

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
        lv_obj_set_style_text_color(title, lv_color_hex(ui::color::kText), 0);
        lv_label_set_text(title, LV_SYMBOL_BLUETOOTH "BLE");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        lv_obj_set_pos(title, 26, 32);

        lv_obj_t* baudLbl = lv_label_create(lv_scr_act());
        lv_label_set_text(baudLbl, "baudRate");
        lv_obj_set_style_text_color(baudLbl, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_style_text_font(baudLbl, &lv_font_montserrat_18, 0);
        lv_obj_set_pos(baudLbl, 190, 5);

        baudList_ = lv_dropdown_create(lv_scr_act());
        lv_obj_set_size(baudList_, 94, 40);
        lv_obj_set_pos(baudList_, 190, 30);
        lv_dropdown_set_options(baudList_,
            "1200\n2400\n4800\n9600\n19200\n38400\n76800\n115200\n128000\n230400\n256000\n460800\n921600");
        // 服务是单例，重进界面要回显实际波特率，避免显示值与串口配置脱节。
        const uint32_t cur = services::ble_uart().baud();
        uint16_t sel = 7;
        for (uint16_t i = 0; i < sizeof(kBauds) / sizeof(kBauds[0]); i++) {
            if (kBauds[i] == cur) { sel = i; break; }
        }
        lv_dropdown_set_selected(baudList_, sel);
        lv_obj_add_event_cb(baudList_, baudChanged_cb, LV_EVENT_VALUE_CHANGED, this);
        ui::style_dropdown(baudList_);

        area_ = lv_textarea_create(lv_scr_act());
        lv_obj_set_size(area_, 258, 120);
        lv_obj_set_pos(area_, 26, 75);
        lv_textarea_set_placeholder_text(area_, "Use '\\n' as the end of the usart information");
        ui::style_textarea(area_);

        // sink 是裸函数指针，退出界面必须置空，避免向已销毁的 textarea 写入。
        s_active_ = this;
        services::ble_uart().set_text_sink(sink_cb);

        // 由桥接服务占用串口消费权，避免 UART 工具同时读取。
        services::serial_router_claim(services::SerialConsumer::BleBridge);
    }

    void onExit() override {
        services::ble_uart().set_text_sink(nullptr);
        s_active_ = nullptr;
        services::serial_router_release(services::SerialConsumer::BleBridge);
    }

private:
    // BLE 服务只保存裸 sink 函数指针、无上下文参数，用指向当前实例的静态指针转接；
    // onExit 先撤 sink 再清指针，保证回调永远不会碰到已销毁的 textarea。
    static WirelessApp* s_active_;

    static void sink_cb(const char* text) {
        if (!s_active_ || !s_active_->area_) return;
        lv_textarea_add_text(s_active_->area_, text);
        lv_textarea_add_text(s_active_->area_, "\n");
    }

    static void baudChanged_cb(lv_event_t* e) {
        lv_obj_t* dd = lv_event_get_target(e);
        char buf[12];
        lv_dropdown_get_selected_str(dd, buf, sizeof(buf));
        services::ble_uart().set_baud((uint32_t)atol(buf));
    }

    lv_obj_t* area_ = nullptr;
    lv_obj_t* baudList_ = nullptr;
};

WirelessApp* WirelessApp::s_active_ = nullptr;

} // namespace

App* wireless_create() { return new (std::nothrow) WirelessApp; }
