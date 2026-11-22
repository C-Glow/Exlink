/**
 * Exlink 固件入口（重构后 ~100 行）
 * 职责：HAL 初始化 → 服务启动 → AppManager 以主菜单启动 → 主循环。
 * 所有业务在 src/app/ 下，硬件抽象在 src/hal/ 下。
 */
#include <Arduino.h>
#include "hal/display.h"
#include "hal/buzzer.h"
#include "app/app_manager.h"
#include "app/app_registry.h"
#include "app/services/ina_service.h"
#include "app/services/ble_uart_service.h"
#include "ui.h" // 图片资源声明

// 开机动画（原 create_boot_animation，属于启动流程而非 App）
static void boot_then_home() {
    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

    lv_obj_t* img = lv_img_create(lv_scr_act());
    lv_img_set_src(img, &ui_img_game3_png);
    lv_obj_set_width(img, LV_SIZE_CONTENT);
    lv_obj_set_height(img, LV_SIZE_CONTENT);
    lv_obj_set_pos(img, 65, 50);
    lv_obj_add_flag(img, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(img, LV_OBJ_FLAG_SCROLLABLE);

    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, img);
    lv_anim_set_exec_cb(&anim, (lv_anim_exec_xcb_t)[](void* obj, int32_t v) {
        lv_obj_set_x((lv_obj_t*)obj, v);
    });
    lv_anim_set_values(&anim, 35, 80);
    lv_anim_set_time(&anim, 450);
    lv_anim_set_path_cb(&anim, lv_anim_path_overshoot);
    lv_anim_set_ready_cb(&anim, [](lv_anim_t*) {
        AppManager::instance().start(home_app());
    });
    lv_anim_start(&anim);
}

void setup() {
    hal::buzzer::init();
    hal::display::init();

    // 后台常驻服务
    AppManager::instance().registerService(&ina_service());
    AppManager::instance().registerService(&ble_uart_service());
    ina_service().begin();       // 阻塞等待 INA226 上线（原 setup 行为）
    ble_uart_service().begin();  // BLE 常驻广播

    // 开机动画结束后进入主菜单（原 ui_init → boot anim → ui_Screen1）
    boot_then_home();
}

void loop() {
    lv_tick_inc(1); // 原由定时器直接调，改由 loop 补（1ms 定时器在 hal/display 保留）
    lv_timer_handler();
    AppManager::instance().loop();
    delay(5);
}
