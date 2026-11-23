#include "display.h"
#include <lvgl.h>
#include <Arduino.h>
#include "pins.h"
#include "buzzer.h"
#include "perf.h"
#include "CST816T.h"

namespace hal {
namespace display {

static TFT_eSPI tft_instance;
static CST816T touch(pins::TOUCH_SDA, pins::TOUCH_SCL, pins::TOUCH_RST, pins::TOUCH_INT);

static lv_disp_draw_buf_t draw_buf;
/* 绘制缓冲：40 行（= 12800 像素，25.6KB）。
 *
 * 原来是半屏 120 行（38400 像素）：80MHz SPI 下单次 flush 要阻塞 7.68ms，
 * 期间 CPU 被完全占住，触摸/按键要等到传输完才能扫描 —— 表现为「掉帧时手感发黏」。
 * 缩到 40 行后单次 flush 约 2.56ms，虽然全屏重绘的总字节数不变，
 * 但「单次阻塞时长」降到 1/3，输入响应明显更跟手。
 *
 * 为什么不用 DMA：TFT_eSPI 在 ESP32-S3 上官方就不支持 DMA
 * （编译警告 "DMA is not supported on the ESP32 S3"），只能同步传输。
 * 所以缩小缓冲是唯一能改善响应延迟的手段。 */
static constexpr int kDrawBufLines = 40;
static lv_color_t buf[SCREEN_W * kDrawBufLines];
lv_indev_t* keypad_indev = nullptr;

TFT_eSPI& tft() { return tft_instance; }

// ---- LVGL flush / 触摸 / 按键回调（原 main.cpp 逻辑原样迁入）----

static void disp_flush_cb(lv_disp_drv_t* disp, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    perf::spi_begin();          /* 只量 SPI 传输本身 */
    tft_instance.startWrite();
    tft_instance.setAddrWindow(area->x1, area->y1, w, h);
    /* swap=true：ST7789 要大端，而 LV_COLOR_16_SWAP=0 时 LVGL 给的是小端，
     * 所以每个像素都要字节交换（走 pushSwapBytePixels）。
     * 想省掉这一步就得开 LV_COLOR_16_SWAP=1，但那会让 main_png.c 里
     * 已生成的图标颜色错乱（那些数据是按小端存的），代价太大。 */
    tft_instance.pushColors((uint16_t*)(void*)&color_p->full, w * h, true);
    tft_instance.endWrite();
    perf::spi_end();
    lv_disp_flush_ready(disp);
}

static void touchpad_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
    TouchInfos tp = touch.GetTouchInfo();
    if (!tp.touching) {
        data->state = LV_INDEV_STATE_REL;
    } else {
        data->state = LV_INDEV_STATE_PR;
        // CST816T 原始坐标系是原生竖屏 240(x) x 320(y)，屏幕 rotation=1 后为横屏 320x240。
        // 实测校准（点四角 + 中心得到）：
        //   左上 (226,23)  右上 (224,275)
        //   左下 (4,40)    右下 (18,278)   中心 (117,129)
        // 结论：屏 X ← 原始 Y（正向），屏 Y ← 原始 X（反向）。
        data->point.x = tp.y;
        data->point.y = SCREEN_H - tp.x;
    }
}

static void keypad_read_cb(lv_indev_drv_t* indev_drv, lv_indev_data_t* data) {
    static uint32_t last_key = 0;
    static uint32_t push_start_time = 0;
    static bool push_pressed = false;
    static uint8_t last_state = 0; // 上一轮键状态，用于边沿检测
    static bool long_sent = false; // 长按是否已触发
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

        // 只在“按下的那一刻”发键值与短鸣，避免按住期间每帧重复触发
        // （原实现会连发 LV_KEY_NEXT/PREV 并每帧 beep，表现为列表飞滚+蜂鸣器长响）
        bool edge = (key_state != last_state);
        last_state = key_state;

        switch (key_state) {
        case 1:
            if (edge) { act_key = LV_KEY_NEXT; last_key = act_key; buzzer::beep(pins::BEEP_MS); }
            else       act_key = last_key;
            break;
        case 2:
            if (edge) { act_key = LV_KEY_PREV; last_key = act_key; buzzer::beep(pins::BEEP_MS); }
            else       act_key = last_key;
            break;
        case 3:
            if (edge) {
                buzzer::beep(pins::BEEP_MS);
                act_key = LV_KEY_ENTER;
                last_key = act_key;
            } else if (!long_sent && millis() - push_start_time >= pins::LONG_PRESS_MS) {
                // 长按只触发一次
                long_sent = true;
                lv_event_send(lv_scr_act(), LV_EVENT_LONG_PRESSED, NULL);
            } else {
                act_key = last_key;
            }
            break;
        }
    } else {
        data->state = LV_INDEV_STATE_REL;
        last_state = 0;
        long_sent = false;
    }
    data->key = last_key;
}

// 1ms 心跳：直接在中断里推进 LVGL 时基。
// 原实现只置一个 flag 却不消费它，lv_tick_inc() 从未被调用，
// 导致 LVGL 时间静止 —— 动画不动、定时器不触发，画面永远停在开机页。
static void IRAM_ATTR onLvglTick() { lv_tick_inc(1); }

void init() {
    Serial.begin(115200);

    // 三向按键必须开内部上拉。按键是接地式接法，重构时漏掉了这三行，
    // 引脚浮空 → digitalRead 随机读到 LOW → 被当作“一直按住”，
    // 表现为列表不停滚动、蜂鸣器跟着一直响。
    pinMode(pins::KEY_RIGHT, INPUT_PULLUP);
    pinMode(pins::KEY_LEFT,  INPUT_PULLUP);
    pinMode(pins::KEY_PUSH,  INPUT_PULLUP);

    tft_instance.init();
    // 面板为 ST7789 320x240，rotation 1 才是物理正确的横屏方向
    // （rotation 3 会上下颠倒）。方向统一由这里负责，LVGL 侧不再叠加。
    tft_instance.setRotation(1);
    touch.begin();

    lv_init();
    lv_disp_draw_buf_init(&draw_buf, buf, NULL, SCREEN_W * kDrawBufLines);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = SCREEN_W;
    disp_drv.ver_res = SCREEN_H;
    disp_drv.flush_cb = disp_flush_cb;
    disp_drv.draw_buf = &draw_buf;
    // 方向由 tft.setRotation() 统一负责，LVGL 侧不再叠加软件旋转，
    // 否则会与硬件旋转重复（原 ILI9341 配置遗留的 ROT_180）。
    disp_drv.sw_rotate = 0;
    disp_drv.rotated = LV_DISP_ROT_NONE;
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
