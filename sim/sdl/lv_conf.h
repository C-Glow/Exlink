/**
 * @file lv_conf.h
 * @brief Exlink PC 仿真的 LVGL 配置壳。
 *
 * 复用固件里的 lib/lvgl/lv_conf.h，使颜色深度、字号、控件开关与刷新周期
 * 都与真机一致；仿真里看到的排版即烧录后的排版。
 *
 * LVGL 在使用 LV_CONF_INCLUDE_SIMPLE 时只会沿 include 路径查找 "lv_conf.h"，
 * 而固件配置位于 lib/lvgl/ 下，因此需要这层转接，并放宽两项会卡死仿真的断言/日志行为。
 */
#ifndef EXLINK_SIM_LV_CONF_H
#define EXLINK_SIM_LV_CONF_H

#include "../../lib/lvgl/lv_conf.h"

// 真机 assert 会 while(1) 停机；仿真改为打印后继续，避免一次断言冻住整个窗口。
// LV_ASSERT_HANDLER 会被拼进 if 语句体，必须是完整语句，不能使用 do/while 结构。
#undef LV_ASSERT_HANDLER_INCLUDE
#undef LV_ASSERT_HANDLER
#define LV_ASSERT_HANDLER_INCLUDE <stdio.h>
#define LV_ASSERT_HANDLER                                                        \
    {                                                                            \
        fputs("[lvgl] ASSERT FAILED (sim, continuing)\n", stdout);                \
        fflush(stdout);                                                          \
    }

// 真机日志走用户回调（LV_LOG_PRINTF 0），仿真直接输出到控制台便于排查。
#undef LV_LOG_PRINTF
#define LV_LOG_PRINTF 1

#endif // EXLINK_SIM_LV_CONF_H
