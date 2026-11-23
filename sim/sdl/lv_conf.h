/**
 * Exlink PC 仿真 —— LVGL 配置壳
 *
 * 直接复用固件里的 lib/lvgl/lv_conf.h：颜色深度、字号、控件开关、刷新周期
 * 全部与真机一致，仿真里看到的排版就是要烧进板子的排版。
 *
 * 之所以留这个文件：LVGL 用 LV_CONF_INCLUDE_SIMPLE 时只会去 include 路径里找
 * "lv_conf.h"，而固件那份在 lib/lvgl/ 下；这层壳把两份接起来，
 * 并只针对 PC 放宽两条「会让仿真直接卡死」的断言/日志行为。
 */
#ifndef EXLINK_SIM_LV_CONF_H
#define EXLINK_SIM_LV_CONF_H

#include "../../lib/lvgl/lv_conf.h"

/* 真机 assert 是 while(1) 停机；仿真里改成打印后继续，
 * 一次断言不应该把整个窗口冻住，否则别的界面也没法看。
 * 注意：LV_ASSERT_HANDLER 会被拼进 if 语句体内，必须是一条完整语句，
 * 不能带自己的 do/while 结构。 */
#undef LV_ASSERT_HANDLER_INCLUDE
#undef LV_ASSERT_HANDLER
#define LV_ASSERT_HANDLER_INCLUDE <stdio.h>
#define LV_ASSERT_HANDLER                                                        \
    {                                                                            \
        fputs("[lvgl] ASSERT FAILED (sim, continuing)\n", stdout);                \
        fflush(stdout);                                                          \
    }

/* 真机日志走用户回调（LV_LOG_PRINTF 0），仿真直接打到控制台便于排查 */
#undef LV_LOG_PRINTF
#define LV_LOG_PRINTF 1

#endif /* EXLINK_SIM_LV_CONF_H */
