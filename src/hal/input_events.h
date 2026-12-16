#pragma once
#include <lvgl.h>

/**
 * @file input_events.h
 * @brief 外壳自定义 LVGL 事件码。
 *
 * 长按 PUSH 返回使用自定义事件码而非 LV_EVENT_LONG_PRESSED：
 * 后者对触摸屏同样生效，会导致长按屏幕被当作返回。
 * 自定义码只有按键扫描代码会发送。
 * LVGL 8 约定自定义事件码从 _LV_EVENT_LAST 之后取值。
 */
#define EXLINK_EVENT_BACK_LONGPRESS ((lv_event_code_t)(_LV_EVENT_LAST + 1))
