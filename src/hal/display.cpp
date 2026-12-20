#include "display.h"

#include <Arduino.h>
#include <lvgl.h>

#include "buzzer.h"
#include "drivers/keys.h"
#include "drivers/panel_st7789.h"
#include "drivers/touch_cst816t.h"
#include "hal/input_events.h"
#include "log.h"
#include "pins.h"
#include "perf.h"

namespace hal {
namespace display {

static lv_disp_draw_buf_t draw_buf;
// 双缓冲各取 40 行：一块通过 SPI DMA 发送时，LVGL 可在另一块继续渲染下一块，
// 把软件绘制与 80MHz 总线传输的时间重叠起来。
static constexpr int kDrawBufLines = 40;
alignas(4) static lv_color_t buf1[SCREEN_W * kDrawBufLines];
alignas(4) static lv_color_t buf2[SCREEN_W * kDrawBufLines];
lv_indev_t* keypad_indev = nullptr;

static void disp_flush_done(void* ctx) {
    lv_disp_flush_ready(static_cast<lv_disp_drv_t*>(ctx));
}

static void disp_wait_cb(lv_disp_drv_t*) {
    // 紧等上一块 DMA：单块传输只有约 2.6ms，毫秒级 delay 会多睡近 1ms 拖慢刷新。
    delayMicroseconds(50);
}

static void disp_flush_cb(lv_disp_drv_t* disp, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    perf::spi_begin();
    // ST7789 需要大端像素；LV_COLOR_16_SWAP=0 时 LVGL 输出小端，必须交换。
    // 改为 LV_COLOR_16_SWAP=1 会导致已生成的小端图标颜色错乱。
    const bool queued = drivers::panel_st7789::push_area(
        area->x1, area->y1, (int)w, (int)h, color_p, true);
    perf::spi_end();
    if (!queued) lv_disp_flush_ready(disp);
}

static void touchpad_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
    drivers::touch_cst816t::Point p = drivers::touch_cst816t::read();
    data->state = p.pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
    if (p.pressed) {
        data->point.x = p.x;
        data->point.y = p.y;
    }
}

// 按键到 LVGL 键码的翻译：边沿检测、提示音与长按事件属于输入语义，
// 去抖和长按计时在 drivers::keys 中完成。
static void keypad_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
    static uint32_t last_key = 0;
    static uint8_t  last_state = 0;

    // 长按用自定义事件码，避免触摸屏长按被误判为返回。
    bool fired_long = false;
    drivers::keys::Key k = drivers::keys::scan(millis());
    if (drivers::keys::long_pressed()) fired_long = true;

    uint8_t key_state = 0;
    if (k == drivers::keys::Key::RIGHT)  key_state = 1;
    if (k == drivers::keys::Key::LEFT)   key_state = 2;
    if (k == drivers::keys::Key::PUSH)   key_state = 3;

    // 只在边沿触发动作，否则按住时列表会连续滚动、蜂鸣器持续重复触发。
    bool edge = (key_state != last_state);
    last_state = key_state;

    uint32_t act_key = 0;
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
        } else {
            act_key = last_key;
        }
        break;
    default:
        break;
    }

    if (fired_long) {
        lv_event_send(lv_scr_act(), EXLINK_EVENT_BACK_LONGPRESS, NULL);
    }

    data->key = last_key;
    data->state = key_state ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

// 1ms 心跳：在定时器中断中直接推进 LVGL 时基。
static void IRAM_ATTR onLvglTick() { lv_tick_inc(1); }

void init() {
    Serial.begin(115200);

    log::info("DISP", "panel/touch/keys init");
    drivers::keys::init();
    drivers::panel_st7789::init();
    drivers::touch_cst816t::init();

    lv_init();
    lv_disp_draw_buf_init(&draw_buf, buf1, buf2, SCREEN_W * kDrawBufLines);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = SCREEN_W;
    disp_drv.ver_res = SCREEN_H;
    disp_drv.flush_cb = disp_flush_cb;
    disp_drv.wait_cb = disp_wait_cb;
    disp_drv.draw_buf = &draw_buf;
    // 方向由 panel 的 setRotation() 统一负责，LVGL 不再叠加软件旋转。
    disp_drv.sw_rotate = 0;
    disp_drv.rotated = LV_DISP_ROT_NONE;
    drivers::panel_st7789::set_transfer_done(disp_flush_done, &disp_drv);
    lv_disp_drv_register(&disp_drv);

    static lv_indev_drv_t touch_drv;
    lv_indev_drv_init(&touch_drv);
    touch_drv.type = LV_INDEV_TYPE_POINTER;
    touch_drv.read_cb = touchpad_read_cb;
    // 与 AppManager 的点击容差保持一致，轻触时的轻微滑动不被误判为滚动。
    touch_drv.scroll_limit = 16;
    lv_indev_drv_register(&touch_drv);

    static lv_indev_drv_t keypad_drv;
    lv_indev_drv_init(&keypad_drv);
    keypad_drv.type = LV_INDEV_TYPE_KEYPAD;
    keypad_drv.read_cb = keypad_read_cb;
    keypad_indev = lv_indev_drv_register(&keypad_drv);

    static hw_timer_t* tickTimer = timerBegin(1000000);
    timerAttachInterrupt(tickTimer, &onLvglTick);
    timerAlarm(tickTimer, 1000, true, 0);

    log::info("DISP", "lvgl %ux%u draw buf %d lines", static_cast<unsigned>(SCREEN_W),
              static_cast<unsigned>(SCREEN_H), kDrawBufLines);
    log::info("DISP", "init done, lvgl v%d.%d.%d", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR,
              LVGL_VERSION_PATCH);
}

Key readKey() {
    if (digitalRead(pins::KEY_RIGHT) == LOW) return Key::RIGHT;
    if (digitalRead(pins::KEY_LEFT)  == LOW) return Key::LEFT;
    if (digitalRead(pins::KEY_PUSH)  == LOW) return Key::PUSH;
    return Key::NONE;
}

} // namespace display
} // namespace hal
