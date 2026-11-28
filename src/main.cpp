/**
 * Exlink 固件入口：HAL 初始化 → 开机动画 → 服务启动 → 主循环。
 * 业务在 src/apps/，硬件抽象在 src/hal/ 与 src/drivers/，外壳只做组合。
 */
#include <Arduino.h>
#include "hal/display.h"
#include "hal/buzzer.h"
#include "hal/i2c_bus.h"
#include "hal/perf.h"
#include "app/app_manager.h"
#include "shell/boot.h"
#include "shell/wiring.h"

void setup() {
    Serial.begin(115200);
    Serial.println("[BOOT] Exlink starting");

    /* 性能监测：默认关闭。排查实机卡顿时定义 EXLINK_PERF，
     * 或运行时在串口发 'P'，每 2 秒打印帧率与分段耗时。 */
#if defined(EXLINK_PERF)
    hal::perf::begin();
#endif

    hal::i2c_bus::ensure();     // 触摸与 INA 共用，必须在 display 之前
    hal::buzzer::init();
    hal::display::init();

    // 先把开机动画推上屏幕，避免后台服务初始化影响显示
    shell::boot::run();
    shell::wiring::init_services();

    Serial.println("[BOOT] setup done");
}

void loop() {
    // lv_tick_inc 已由 hal/display 的 1ms 硬件定时器负责，此处不再重复调用。
    hal::perf::frame_begin();

    // 返回距下个 LVGL 定时器到期的毫秒数，用它决定睡多久比固定 delay 更准。
    uint32_t next_ms = lv_timer_handler();

    hal::perf::app_begin();
    AppManager::instance().loop(millis());
    hal::perf::app_end();

    hal::buzzer::tick(); // 非阻塞关响

    /* 必须让出 CPU：loop() 由 FreeRTOS loopTask（优先级 1）驱动，没有隐含
     * yield。实测完全不睡时空转到 72000+ fps，功耗升高且同优先级的 BLE /
     * IDLE 任务拿不到时间片。
     * 睡到 lv_timer_handler() 算出的下个到期时刻：上限 5ms（触摸 8ms 轮询，
     * 睡久手感发钝），下限 1ms（保证 FreeRTOS 能切走）。
     * delay 放在 frame_end() 之前，perf 的 frame 时间才包含睡眠，
     * fps 才是真实循环频率而非纯计算速度。 */
    if (next_ms == 0) next_ms = 1;
    if (next_ms > 5) next_ms = 5;
    delay(next_ms);

    hal::perf::frame_end();
}
