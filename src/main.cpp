/**
 * Exlink 固件入口
 * 职责：HAL 初始化 → 开机动画 → 服务启动 → 主循环。
 * 所有业务在 src/app/ 下，硬件抽象在 src/hal/ 下。
 */
#include <Arduino.h>
#include "hal/display.h"
#include "hal/buzzer.h"
#include "hal/perf.h"
#include "app/app_manager.h"
#include "app/app_registry.h"
#include "app/services/ina_service.h"
#include "app/services/ble_uart_service.h"
#include "ui.h" // 图片资源声明

// 动画执行回调（原 event.c anim_cb1/anim_cb2）
static void anim_set_x(void* obj, int32_t v) { lv_obj_set_x((lv_obj_t*)obj, v); }
static void anim_set_y(void* obj, int32_t v) { lv_obj_set_y((lv_obj_t*)obj, v); }

/**
 * 开机动画（原 ui.c create_boot_animation）
 * 三元素滑入 + 2000ms 停留闸门，结束后进入主菜单。
 */
static void boot_then_home() {
    constexpr int LINE_X1 = 30, LINE_Y1 = 34, LINE_X2 = 30, LINE_Y2 = 120;

    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);

    // 素材1：logo 图（x 方向滑入）
    lv_obj_t* img = lv_img_create(lv_scr_act());
    lv_img_set_src(img, &ui_img_game3_png);
    lv_obj_set_width(img, LV_SIZE_CONTENT);
    lv_obj_set_height(img, LV_SIZE_CONTENT);
    lv_obj_set_pos(img, 60, 36);
    lv_obj_add_flag(img, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(img, LV_OBJ_FLAG_SCROLLABLE);

    // 素材2：青色装饰线（y 方向下画）
    lv_obj_t* line = lv_line_create(lv_scr_act());
    static lv_point_t points[] = {{LINE_X1, LINE_Y1}, {LINE_X2, LINE_Y2}};
    lv_line_set_points(line, points, 2);
    lv_obj_set_style_line_width(line, 10, 0);
    lv_obj_set_style_line_color(line, lv_color_hex(0x3B82F6), 0);
    lv_obj_set_style_line_rounded(line, true, LV_PART_MAIN);

    // 素材3：Exlink 字标（y 方向上滑）
    lv_obj_t* logo = lv_img_create(lv_scr_act());
    lv_img_set_src(logo, &Exlink_png);
    lv_obj_set_width(logo, LV_SIZE_CONTENT);
    lv_obj_set_height(logo, LV_SIZE_CONTENT);
    lv_img_set_size_mode(logo, LV_IMG_SIZE_MODE_REAL);
    lv_img_set_zoom(logo, 115);        // 45%: 210->95px，避免超出 320 宽
    lv_obj_set_pos(logo, 112, 150);
    lv_obj_add_flag(logo, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(logo, LV_OBJ_FLAG_SCROLLABLE);

    // 动画1：图 x 35→80
    lv_anim_t anim1;
    lv_anim_init(&anim1);
    lv_anim_set_var(&anim1, img);
    lv_anim_set_exec_cb(&anim1, anim_set_x);
    lv_anim_set_values(&anim1, 20, 60);
    lv_anim_set_time(&anim1, 450);
    lv_anim_set_path_cb(&anim1, lv_anim_path_overshoot);

    // 动画2：红线下画
    lv_anim_t anim2;
    lv_anim_init(&anim2);
    lv_anim_set_var(&anim2, line);
    lv_anim_set_exec_cb(&anim2, anim_set_y);
    lv_anim_set_values(&anim2, -100, 15);
    lv_anim_set_time(&anim2, 450);
    lv_anim_set_path_cb(&anim2, lv_anim_path_overshoot);

    // 动画3：字标上滑
    lv_anim_t anim3;
    lv_anim_init(&anim3);
    lv_anim_set_var(&anim3, logo);
    lv_anim_set_exec_cb(&anim3, anim_set_y);
    lv_anim_set_values(&anim3, 210, 150);
    lv_anim_set_time(&anim3, 450);
    lv_anim_set_path_cb(&anim3, lv_anim_path_overshoot);

    // 时间线（偏移与原版一致）
    lv_anim_timeline_t* timeline = lv_anim_timeline_create();
    lv_anim_timeline_add(timeline, 0, &anim1);
    lv_anim_timeline_add(timeline, 150, &anim2);
    lv_anim_timeline_add(timeline, 200, &anim3);
    lv_anim_timeline_start(timeline);

    // 停留 2000ms 后进主菜单。
    // 原版用第 4 个动画（起止值相同）当闸门，这种写法的 ready_cb 不一定会
    // 被触发，表现为一直停在开机页。改用一次性 lv_timer 更可靠。
    lv_timer_t* gate = lv_timer_create([](lv_timer_t* t) {
        lv_timer_del(t);
        AppManager::instance().start(home_app());
#if defined(EXLINK_START_DSO)
        /* 仅用于性能实测：直接进示波器界面（有持续刷新的最重场景），
         * 不定义这个宏时行为完全不变。 */
        AppManager::instance().push(dso_app());
#endif
    }, 2000, nullptr);
    lv_timer_set_repeat_count(gate, 1);
}

void setup() {
    Serial.begin(115200);
    Serial.println("[BOOT] Exlink starting");

    /* 性能监测：默认关闭。
     * 排查「实机卡顿」时打开，每 2 秒打印一次帧率与分段耗时。
     * 打开方式：编译时定义 EXLINK_PERF，或运行时在串口发 'P'。 */
#if defined(EXLINK_PERF)
    hal::perf::begin();
#endif

    hal::buzzer::init();
    hal::display::init();

    // 先把开机动画推上屏幕，避免后台服务初始化影响显示
    boot_then_home();

    // 后台常驻服务（begin 均为非阻塞，探不到只在后台重试）
    AppManager::instance().registerService(&ina_service());
    AppManager::instance().registerService(&ble_uart_service());
    ina_service().begin();       // I2C 初始化 + 首次探测
    ble_uart_service().begin();  // BLE 常驻广播

    Serial.println("[BOOT] setup done");
}

void loop() {
    // lv_tick_inc 已由 hal/display 的 1ms 硬件定时器负责，此处不再重复调用。
    hal::perf::frame_begin();

    // 返回值 = 距下一个需要处理的 LVGL 定时器还有多少毫秒。
    // 用它决定睡多久，比固定 delay 更省也更准。
    uint32_t next_ms = lv_timer_handler();

    hal::perf::app_begin();
    AppManager::instance().loop();
    hal::perf::app_end();

    hal::buzzer::tick(); // 非阻塞关响

    /* 必须让出 CPU。
     *
     * 实测：完全不睡时主循环空转到 72000+ fps（每帧 0.01ms），
     * CPU 一直被 loopTask 占着 —— Arduino 的 loop() 由 FreeRTOS 的
     * loopTask（优先级 1）驱动，没有隐含的 yield。空转的后果：
     *   - 功耗/发热明显升高；
     *   - IDLE 任务拿不到时间片，同优先级的 BLE/系统任务被挤压。
     *
     * 睡多久用 lv_timer_handler() 的返回值：它已经算好了下一个定时器
     * 什么时候到期，睡到那之前即可。
     * 上限 5ms：触摸是 8ms 轮询，睡太久会让手感发钝；
     * 至少 1ms：保证 FreeRTOS 一定能切走。
     *
     * 注意 delay 放在 frame_end() 之前：这样 perf 统计的 frame 时间
     * 包含睡眠，fps 才是「真实循环频率」而不是「纯计算速度」。 */
    if (next_ms == 0) next_ms = 1;
    if (next_ms > 5) next_ms = 5;
    delay(next_ms);

    hal::perf::frame_end();
}
