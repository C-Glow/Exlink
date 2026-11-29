/**
 * Exlink 固件入口：HAL 初始化 → 开机动画 → 服务启动 → 主循环。
 * 业务在 src/apps/，硬件抽象在 src/hal/ 与 src/drivers/，外壳只做组合。
 */
#include <Arduino.h>
#include <esp_system.h>

#include "hal/display.h"
#include "hal/buzzer.h"
#include "hal/i2c_bus.h"
#include "hal/log.h"
#include "hal/perf.h"
#include "app/app_manager.h"
#include "shell/boot.h"
#include "shell/wiring.h"

namespace {

/* 现场最先要看的就是"为什么重启"：看门狗、掉电、软复位必须一眼分得清，
 * 否则一个反复重启的板子只能靠猜。 */
const char* reset_reason_name(esp_reset_reason_t r) {
    switch (r) {
    case ESP_RST_POWERON:
        return "power-on";
    case ESP_RST_EXT:
        return "external";
    case ESP_RST_SW:
        return "software";
    case ESP_RST_PANIC:
        return "panic";
    case ESP_RST_INT_WDT:
        return "int-wdt";
    case ESP_RST_TASK_WDT:
        return "task-wdt";
    case ESP_RST_WDT:
        return "wdt";
    case ESP_RST_DEEPSLEEP:
        return "deepsleep";
    case ESP_RST_BROWNOUT:
        return "brownout";
    case ESP_RST_SDIO:
        return "sdio";
    default:
        return "other";
    }
}

} // namespace

void setup() {
    Serial.begin(115200);

    /* 启动横幅：编译时间用于确认烧的是哪一版固件（没有版本号宏，构建戳最直接），
     * 复位原因与内存余量是现场排障最先要问的三件事。 */
    hal::log::info("BOOT", "Exlink starting, build %s %s", __DATE__, __TIME__);
    const esp_reset_reason_t rst = esp_reset_reason();
    hal::log::info("BOOT", "reset reason: %s (%d)", reset_reason_name(rst), static_cast<int>(rst));
    hal::log::info("BOOT", "heap free=%luKB min=%luKB",
                   static_cast<unsigned long>(ESP.getFreeHeap() / 1024),
                   static_cast<unsigned long>(ESP.getMinFreeHeap() / 1024));
    hal::log::info("BOOT", "psram free=%luKB total=%luKB",
                   static_cast<unsigned long>(ESP.getFreePsram() / 1024),
                   static_cast<unsigned long>(ESP.getPsramSize() / 1024));

    /* 性能监测：默认关闭。排查实机卡顿时定义 EXLINK_PERF，
     * 或运行时在串口发 'P'，每 2 秒打印帧率与分段耗时。 */
#if defined(EXLINK_PERF)
    hal::perf::begin();
#endif

    hal::i2c_bus::ensure();     // 触摸与 INA 共用，必须在 display 之前
    hal::buzzer::init();
    hal::display::init();
    hal::log::info("BOOT", "hal ready at %lu ms", static_cast<unsigned long>(millis()));

    // 先把开机动画推上屏幕，避免后台服务初始化影响显示
    shell::boot::run();
    shell::wiring::init_services();

    hal::log::info("BOOT", "setup done at %lu ms", static_cast<unsigned long>(millis()));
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
