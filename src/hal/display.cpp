#include "display.h"

#include <Arduino.h>
#include <lvgl.h>

#include "buzzer.h"
#include "drivers/keys.h"
#include "drivers/panel_st7789.h"
#include "drivers/touch_cst816t.h"
#include "hal/input_events.h"  // EXLINK_EVENT_BACK_LONGPRESS（长按 PUSH 返回的事件码）
#include "log.h"
#include "pins.h"
#include "perf.h"

namespace hal {
namespace display {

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

// ---- LVGL 回调：只做"LVGL 语义"与"驱动"之间的翻译 ----

static void disp_flush_cb(lv_disp_drv_t* disp, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    perf::spi_begin();          /* 只量 SPI 传输本身 */
    /* swap=true：ST7789 要大端，而 LV_COLOR_16_SWAP=0 时 LVGL 给的是小端，
     * 所以每个像素都要字节交换。想省掉这一步就得开 LV_COLOR_16_SWAP=1，
     * 但那会让 main_png.c 里已生成的图标颜色错乱（那些数据是按小端存的），
     * 代价太大。 */
    drivers::panel_st7789::push_area(area->x1, area->y1, (int)w, (int)h, color_p, true);
    perf::spi_end();
    lv_disp_flush_ready(disp);
}

static void touchpad_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
    drivers::touch_cst816t::Point p = drivers::touch_cst816t::read();
    data->state = p.pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
    if (p.pressed) {
        data->point.x = p.x;
        data->point.y = p.y;
    }
}

/**
 * 按键 → LVGL 键码。
 *
 * 这里是"边沿检测 + 蜂鸣 + 长短按"三件事的落点，都是 LVGL 输入语义而非硬件语义；
 * 硬件层的去抖与长按计时在 drivers::keys 里。
 */
static void keypad_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
    static uint32_t last_key = 0;
    static uint8_t  last_state = 0;   // 上一轮键状态，用于边沿检测

    /* 长按用自定义事件码而不是 LV_EVENT_LONG_PRESSED：
     * 后者对触摸屏也生效，会让「长按屏幕」被误判为返回。 */
    bool fired_long = false;
    drivers::keys::Key k = drivers::keys::scan(millis());
    if (drivers::keys::long_pressed()) fired_long = true;

    uint8_t key_state = 0;
    if (k == drivers::keys::Key::RIGHT)  key_state = 1;
    if (k == drivers::keys::Key::LEFT)   key_state = 2;
    if (k == drivers::keys::Key::PUSH)   key_state = 3;

    /* 只在边沿发键码：按住不放时若每帧都发 LV_KEY_NEXT/PREV，
     * 列表会飞滚、蜂鸣器也会长响（原实现的真实故障）。 */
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

// 1ms 心跳：直接在中断里推进 LVGL 时基。
// 原实现只置一个 flag 却不消费它，lv_tick_inc() 从未被调用，
// 导致 LVGL 时间静止 —— 动画不动、定时器不触发，画面永远停在开机页。
static void IRAM_ATTR onLvglTick() { lv_tick_inc(1); }

void init() {
    Serial.begin(115200);

    log::info("DISP", "panel/touch/keys init");
    drivers::keys::init();
    drivers::panel_st7789::init();
    drivers::touch_cst816t::init();

    lv_init();
    lv_disp_draw_buf_init(&draw_buf, buf, NULL, SCREEN_W * kDrawBufLines);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = SCREEN_W;
    disp_drv.ver_res = SCREEN_H;
    disp_drv.flush_cb = disp_flush_cb;
    disp_drv.draw_buf = &draw_buf;
    // 方向由 panel 的 setRotation() 统一负责，LVGL 侧不再叠加软件旋转，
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

    log::info("DISP", "lvgl %ux%u draw buf %d lines", static_cast<unsigned>(SCREEN_W),
              static_cast<unsigned>(SCREEN_H), kDrawBufLines);
    /* LVGL 版本一起记下来：8.2 与 8.3 的 API/行为差异踩过坑，日志里有版本才追得动。 */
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
