/**
 * @file main.cpp
 * @brief Exlink 固件入口：HAL 初始化 → 开机画面 → 服务装配 → 主循环。
 *
 * 业务位于 src/apps/，硬件抽象位于 src/hal/ 与 src/drivers/，本文件只做组合。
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

/** @brief 将复位原因转为可读名称，便于现场区分看门狗、掉电与软复位。 */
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

    // 编译时间用于确认烧录版本（无版本号宏，构建戳最直接）；复位原因与内存余量用于现场排障。
    hal::log::info("BOOT", "Exlink starting, build %s %s", __DATE__, __TIME__);
    const esp_reset_reason_t rst = esp_reset_reason();
    hal::log::info("BOOT", "reset reason: %s (%d)", reset_reason_name(rst), static_cast<int>(rst));
    hal::log::info("BOOT", "heap free=%luKB min=%luKB",
                   static_cast<unsigned long>(ESP.getFreeHeap() / 1024),
                   static_cast<unsigned long>(ESP.getMinFreeHeap() / 1024));
    hal::log::info("BOOT", "psram free=%luKB total=%luKB",
                   static_cast<unsigned long>(ESP.getFreePsram() / 1024),
                   static_cast<unsigned long>(ESP.getPsramSize() / 1024));

    // 性能监测默认关闭：定义 EXLINK_PERF 或在串口发送 'P' 启用，每 2 秒打印帧率与分段耗时。
#if defined(EXLINK_PERF)
    hal::perf::begin();
#endif

    hal::i2c_bus::ensure();     // 触摸与 INA 共用，必须先于 display 初始化
    hal::buzzer::init();
    hal::display::init();
    hal::log::info("BOOT", "hal ready at %lu ms", static_cast<unsigned long>(millis()));

    // 先启动开机画面，避免后台服务初始化阻塞首帧显示
    shell::boot::run();
    shell::wiring::init_services();

    hal::log::info("BOOT", "setup done at %lu ms", static_cast<unsigned long>(millis()));
}

void loop() {
    // lv_tick_inc 由 hal/display 的 1ms 硬件定时器驱动，此处不重复调用。
    hal::perf::frame_begin();

    // 返回距下一个 LVGL 定时器到期的毫秒数，据此休眠比固定延时更准确。
    uint32_t next_ms = lv_timer_handler();

    hal::perf::app_begin();
    AppManager::instance().loop(millis());
    hal::perf::app_end();

    hal::buzzer::tick();

    // 必须主动让出 CPU：loopTask（优先级 1）无隐式 yield，忙等会饿死同优先级任务并抬高功耗。
    // 休眠到下一个 LVGL 定时器到期：上限 5ms 以免触摸（8ms 轮询）响应发钝，下限 1ms 保证任务切换。
    // delay 放在 frame_end() 之前，使帧耗时和 fps 包含睡眠，反映真实循环频率。
    if (next_ms == 0) next_ms = 1;
    if (next_ms > 5) next_ms = 5;
    delay(next_ms);

    hal::perf::frame_end();
}
