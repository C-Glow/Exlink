#pragma once
#include <lvgl.h>

/**
 * 长按 PUSH 键返回用的自定义事件码。
 *
 * 为什么不用 LV_EVENT_LONG_PRESSED：该事件码对触摸屏同样会触发
 * （按住屏幕约 400ms 就发）。于是用户在子页面长按屏幕会被当成返回，
 * pop 回主菜单时手指还没松开，松手那次点击又落在主菜单格子上 →
 * 立刻又进入子页面，表现为「退出一下又自己进来」。
 *
 * 用自定义码后语义明确：只有按键扫描代码会发送它，
 * 触摸长按永远进不到返回逻辑。
 *
 * LVGL 8 约定：用户自定义事件码取 _LV_EVENT_LAST 之后的值
 * （v9 才改名为 LV_EVENT_CUSTOM_FIRST）。
 */
#define EXLINK_EVENT_BACK_LONGPRESS ((lv_event_code_t)(_LV_EVENT_LAST + 1))
