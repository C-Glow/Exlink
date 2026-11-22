#include "display.h"
#include <lvgl.h>
#include <Arduino.h>
#include "pins.h"
#include "buzzer.h"
#include "CST816T.h"

namespace hal {
namespace display {

static TFT_eSPI tft_instance;
static CST816T touch(pins::TOUCH_SDA, pins::TOUCH_SCL, pins::TOUCH_RST, pins::TOUCH_INT);

static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[SCREEN_W * SCREEN_H / 2];
lv_indev_t* keypad_indev = nullptr;

TFT_eSPI& tft() { return tft_instance; }

// ---- LVGL flush / 触摸 / 按键回调（原 main.cpp 逻辑原样迁入）----

static void disp_flush_cb(lv_disp_drv_t* disp, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    tft_instance.startWrite();
    tft_instance.setAddrWindow(area->x1, area->y1, w, h);
    tft_instance.pushColors((uint16_t*)(void*)&color_p->full, w * h, true);
    tft_instance.endWrite();
    lv_disp_flush_ready(disp);
}

static void touchpad_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
    TouchInfos tp = touch.GetTouchInfo();
    if (!tp.touching) {
        data->state = LV_INDEV_STATE_REL;
    } else {
        data->state = LV_INDEV_STATE_PR;
        data->point.x = SCREEN_W - tp.y;
        data->point.y = tp.x;
    }
}

static void keypad_read_cb(lv_indev_drv_t* indev_drv, lv_indev_data_t* data) {
    static uint32_t last_key = 0;
    static uint32_t push_start_time = 0;
    static bool push_pressed = false;
    uint8_t key_state = 0;
    uint32_t act_key = 0;

    if (digitalRead(pins::KEY_RIGHT) == LOW) {
        key_state = 1;
    } else if (digitalRead(pins::KEY_LEFT) == LOW) {
        key_state = 2;
    } else if (digitalRead(pins::KEY_PUSH) == LOW) {
        if (!push_pressed) {
            push_pressed = true;
            push_start_time = millis();
        }
        key_state = 3;
    } else {
        key_state = 0;
        push_pressed = false;
    }

    if (key_state != 0) {
        data->state = LV_INDEV_STATE_PR;
        switch (key_state) {
        case 1:
            act_key = LV_KEY_NEXT;
            last_key = act_key;
            break;
        case 2:
            act_key = LV_KEY_PREV;
            last_key = act_key;
            break;
        case 3:
            if (millis() - push_start_time >= pins::LONG_PRESS_MS) {
                lv_event_send(lv_scr_act(), LV_EVENT_LONG_PRESSED, NULL);
            } else {
                act_key = LV_KEY_ENTER;
                last_key = act_key;
            }
            break;
        }
        buzzer::beep();
    } else {
        data->state = LV_INDEV_STATE_REL;
    }
    data->key = last_key;
}

static volatile bool lvgl_tick_flag = false;
static void IRAM_ATTR onLvglTick() { lvgl_tick_flag = true; }

void init() {
    Serial.begin(115200);
    tft_instance.init();
    tft_instance.setRotation(3);
    touch.begin();

    lv_init();
    lv_disp_draw_buf_init(&draw_buf, buf, NULL, SCREEN_W * SCREEN_H / 2);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = SCREEN_W;
    disp_drv.ver_res = SCREEN_H;
    disp_drv.flush_cb = disp_flush_cb;
    disp_drv.draw_buf = &draw_buf;
    disp_drv.sw_rotate = 1;
    disp_drv.rotated = LV_DISP_ROT_180;
    lv_disp_drv_register(&disp_drv);

    static lv_indev_drv_t touch_drv;
    lv_indev_drv_init(&touch_drv);
    touch_drv.type = LV_INDEV_TYPE_POINTER;
    touch_drv.read_cb = touchpad_read_cb;
    lv_indev_drv_register(&touch_drv);

    static lv_indev_drv_t keypad_drv;
    lv_indev_drv_init(&keypad_drv);
    keypad_drv.type = LV_INDEV_TYPE_KEYPAD;
    keypad_drv.read_cb = keypad_read_cb;
    keypad_indev = lv_indev_drv_register(&keypad_drv);

    // 1ms LVGL 心跳（Arduino 核心 3.x 定时器 API）
    static hw_timer_t* tickTimer = timerBegin(1000000);
    timerAttachInterrupt(tickTimer, &onLvglTick);
    timerAlarm(tickTimer, 1000, true, 0);
}

Key readKey() {
    if (digitalRead(pins::KEY_RIGHT) == LOW) return Key::RIGHT;
    if (digitalRead(pins::KEY_LEFT)  == LOW) return Key::LEFT;
    if (digitalRead(pins::KEY_PUSH)  == LOW) return Key::PUSH;
    return Key::NONE;
}

} // namespace display
} // namespace hal
