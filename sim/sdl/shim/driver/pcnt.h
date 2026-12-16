#pragma once
/**
 * @file pcnt.h
 * @brief Exlink PC 仿真的 ESP32 PCNT（脉冲计数）替身。
 *
 * 语义与硬件一致：计数器持续累加，clear 才清零。
 * 实现位于 sim/sdl/shim/sim_pcnt.cpp。
 */
#include <cstdint>

typedef int pcnt_unit_t;
typedef int pcnt_channel_t;

enum { PCNT_UNIT_0 = 0, PCNT_UNIT_1 = 1, PCNT_UNIT_2 = 2, PCNT_UNIT_3 = 3 };
enum { PCNT_CHANNEL_0 = 0, PCNT_CHANNEL_1 = 1 };
enum { PCNT_PIN_NOT_USED = -1 };
enum { PCNT_MODE_KEEP = 0, PCNT_MODE_REVERSE = 1, PCNT_MODE_DISABLE = 2 };
enum { PCNT_COUNT_DIS = 0, PCNT_COUNT_INC = 1, PCNT_COUNT_DEC = 2 };

/** @brief 单通道脉冲计数配置。 */
typedef struct {
    int            pulse_gpio_num;
    int            ctrl_gpio_num;
    int            lctrl_mode;
    int            hctrl_mode;
    int            pos_mode;
    int            neg_mode;
    pcnt_unit_t    unit;
    pcnt_channel_t channel;
} pcnt_config_t;

int16_t sim_pcnt_take(void);
void    sim_pcnt_clear(void);
void    sim_pcnt_pause(bool paused);

inline int pcnt_unit_config(const pcnt_config_t*) { sim_pcnt_clear(); return 0; }
inline int pcnt_counter_clear(pcnt_unit_t) { sim_pcnt_clear(); return 0; }
inline int pcnt_counter_pause(pcnt_unit_t) { sim_pcnt_pause(true); return 0; }
inline int pcnt_counter_resume(pcnt_unit_t) { sim_pcnt_pause(false); return 0; }
inline int pcnt_counter_set_filter(pcnt_unit_t, uint16_t) { return 0; }
inline int pcnt_set_mode(pcnt_unit_t, pcnt_channel_t, int, int) { return 0; }
inline int pcnt_set_pin(pcnt_unit_t, pcnt_channel_t, int, int) { return 0; }
inline int pcnt_get_counter_value(pcnt_unit_t, int16_t* out) {
    if (out) *out = sim_pcnt_take();
    return 0;
}
