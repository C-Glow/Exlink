/**
 * @file sim_pcnt.cpp
 * @brief Exlink PC 仿真的 PCNT 计数器模型。
 *
 * 硬件语义：计数器持续累加脉冲，pcnt_counter_clear() 才清零。
 * 固件频率计每 125ms 读取一次计数值、乘 8 后清零，因此这里必须实现为累积值
 * 而非增量，否则读数会小两个数量级。
 */
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "sim_hw.h"

namespace {

double  g_acc      = 0.0; ///< 未取整的累积脉冲
int32_t g_count    = 0;   ///< 已取整、对外可见的计数
double  g_lastTime = -1.0;
bool    g_paused   = false;

void accumulate() {
    // 使用仿真时钟：快进模式下真实时间几乎不流逝，频率计仍须照常累加脉冲。
    double now = sim::clock_seconds();
    if (g_lastTime < 0) {
        g_lastTime = now;
        return;
    }
    if (g_paused) {
        g_lastTime = now;
        return;
    }
    double dt = now - g_lastTime;
    g_lastTime = now;
    if (dt <= 0) return;
    g_acc += dt * (double)sim::config().pcntFreqHz;
    int32_t whole = (int32_t)g_acc;
    g_acc -= whole;
    g_count += whole;
}

bool debug_on() {
    static int on = -1;
    if (on < 0) on = getenv("EXLINK_PCNT_DBG") ? 1 : 0;
    return on == 1;
}

} // namespace

/// @brief 读取当前累积计数，供 driver/pcnt.h 调用。
int16_t sim_pcnt_take(void) {
    accumulate();
    if (debug_on()) {
        fprintf(stderr, "[pcnt] take  t=%.3f count=%d\n", sim::now_ms() / 1000.0,
                (int)g_count);
    }
    if (g_count > 32767) g_count = 32767;
    return (int16_t)g_count;
}

/// @brief 清零累积脉冲。
void sim_pcnt_clear(void) {
    accumulate();
    if (debug_on()) {
        fprintf(stderr, "[pcnt] clear t=%.3f count=%d\n", sim::now_ms() / 1000.0,
                (int)g_count);
    }
    g_count = 0;
    g_acc   = 0.0;
}

/// @brief 暂停或恢复脉冲累积。
void sim_pcnt_pause(bool paused) {
    accumulate();
    g_paused = paused;
}
