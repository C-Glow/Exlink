#pragma once
#include <lvgl.h>

/** @brief 图片资源声明（定义在生成的 images.c / icon_*.c 中）。 */

LV_IMG_DECLARE(ui_img_game3_png);
LV_IMG_DECLARE(Exlink_png);
LV_IMG_DECLARE(pinmap_png);
LV_IMG_DECLARE(power_png);
LV_IMG_DECLARE(pwm_png);
LV_IMG_DECLARE(usarthelper_png);
LV_IMG_DECLARE(i2c_png);
LV_IMG_DECLARE(voltmeter_png);
LV_IMG_DECLARE(DSO_png);
LV_IMG_DECLARE(wireless_png);
LV_IMG_DECLARE(readme_png);
LV_IMG_DECLARE(pwmint_png);
LV_IMG_DECLARE(FREcounter_png);
LV_IMG_DECLARE(kobe_png);
LV_IMG_DECLARE(game2048_png);
LV_IMG_DECLARE(settings_icon_png);

// 桌面图标预先合成到黑底并缩为 59px，绘制时按 1:1 直接拷贝，
// 避免滚动重绘时逐像素做 alpha 混合和缩放。
LV_IMG_DECLARE(home_pinmap_png);
LV_IMG_DECLARE(home_power_png);
LV_IMG_DECLARE(home_pwm_png);
LV_IMG_DECLARE(home_usarthelper_png);
LV_IMG_DECLARE(home_i2c_png);
LV_IMG_DECLARE(home_voltmeter_png);
LV_IMG_DECLARE(home_DSO_png);
LV_IMG_DECLARE(home_wireless_png);
LV_IMG_DECLARE(home_FREcounter_png);
LV_IMG_DECLARE(home_readme_png);
LV_IMG_DECLARE(home_game2048_png);
LV_IMG_DECLARE(home_settings_icon_png);
