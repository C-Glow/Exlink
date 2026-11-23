/**
 * Exlink PC 仿真 —— 主入口
 *
 * 与固件 src/main.cpp 的启动流程一一对应：
 *   buzzer::init() → display::init() → 注册后台服务 → 服务 begin() → 开机动画 → 主菜单
 * 区别只在于 display::init() 背后是 SDL3 窗口而不是 TFT_eSPI。
 *
 * 运行期快捷键（只在仿真里存在，固件没有）：
 *   R          回到主菜单（等价于重新 start(home)）
 *   F1         数控电源输出开/关（影响 INA226 读数与 ADC 波形）
 *   F2         BLE 连接状态切换（无线串口界面会跟着变）
 *   F3         往串口 RX 注入一行测试数据（串口助手 / 无线串口可见）
 *   F4         切换模拟输入波形（正弦 2Hz / 50Hz / 三角近似）
 *   S          截屏到 sim/sdl/out/frame_NNNN.bmp
 *   P          打印当前屏幕控件矩形（排查排版）
 *   ESC / 关窗 退出
 */
/* 自己提供 main()，不要 SDL 的 main 宏包装 */
#define SDL_MAIN_HANDLED 1
#include <SDL3/SDL.h>

#include <Arduino.h>
#include <lvgl.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "app/app_manager.h"
#include "app/app_registry.h"
#include "app/services/ina_service.h"
#include "app/services/ble_uart_service.h"
#include "hal/buzzer.h"
#include "hal/display.h"
#include "layout_check.h"
#include "sim_autopilot.h"
#include "sim_hw.h"
#include "ui.h"



/* ============================== 命令行 ============================== */

namespace {

struct Options {
    int         frames     = -1;    /* >0：跑完 N 帧自动退出（CI / 出图用） */
    const char* shot       = nullptr; /* 退出前截一张图 */
    int         shotFrame  = 30;
    const char* startApp   = nullptr; /* 直接进某个 App（按名字匹配） */
    bool        quiet      = false;
    int         dumpAt     = -1;
    int         layoutAt   = -1;
    const char* inject     = nullptr;
    int         injectAt   = 20;
    bool        fast       = false;
    int         fps        = 60;
    const char* autopilot  = nullptr;
};

Options g_opt;

void parse_args(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        if (!strcmp(a, "--frames") && i + 1 < argc) {
            g_opt.frames = atoi(argv[++i]);
        } else if (!strcmp(a, "--shot") && i + 1 < argc) {
            g_opt.shot = argv[++i];
        } else if (!strcmp(a, "--shot-frame") && i + 1 < argc) {
            g_opt.shotFrame = atoi(argv[++i]);
        } else if (!strcmp(a, "--app") && i + 1 < argc) {
            g_opt.startApp = argv[++i];
        } else if (!strcmp(a, "--autopilot") && i + 1 < argc) {
            g_opt.autopilot = argv[++i];
        } else if (!strcmp(a, "--inject") && i + 1 < argc) {
            g_opt.inject = argv[++i];
        } else if (!strcmp(a, "--inject-at") && i + 1 < argc) {
            g_opt.injectAt = atoi(argv[++i]);
        } else if (!strcmp(a, "--layout") && i + 1 < argc) {
            g_opt.layoutAt = atoi(argv[++i]);
        } else if (!strcmp(a, "--dump") && i + 1 < argc) {
            g_opt.dumpAt = atoi(argv[++i]);
        } else if (!strcmp(a, "--fast")) {
            g_opt.fast = true;
        } else if (!strcmp(a, "--fps") && i + 1 < argc) {
            g_opt.fps = atoi(argv[++i]);
        } else if (!strcmp(a, "--quiet")) {
            g_opt.quiet = true;
        } else if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
            printf(
                "Exlink 仿真器\n"
                "  --frames N        跑 N 帧后退出（默认一直跑）\n"
                "  --shot PATH       退出前把画面存成 BMP\n"
                "  --shot-frame N    第 N 帧截图（默认 30）\n"
                "  --app NAME        启动后直接进入指定 App（PINMAP/DC POWER/PWM OUT/...）\n"
                "  --fast            无人值守快进：关 vsync 尽快出帧（出图 / CI 用）\n"
                "  --fps N           目标帧率（默认 60；超过显示器刷新率会撕裂）\n"
                "  --quiet           不打印固件串口输出\n"
                "环境变量：EXLINK_LOAD_OHM / EXLINK_ADC_HZ / EXLINK_ADC_AMP / EXLINK_PCNT_HZ\n");
            exit(0);
        }
    }
}

/* ============================== 开机动画 ============================== */

/* 与固件 main.cpp 的 boot_then_home() 同一份逻辑：图标从左滑入，
 * 动画结束后切到主菜单。 */
void boot_then_home() {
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

/* 按名字直接进某个 App（跳过开机动画，方便调单个界面） */
bool goto_app(const char* name) {
    if (!name || !*name) return false;
    AppManager::instance().start(home_app());
    for (App* a : app_registry::apps) {
        if (a && a->name() && !strcasecmp(a->name(), name)) {
            if (a == &home_app()) return true;
            AppManager::instance().push(*a);
            return true;
        }
    }
    fprintf(stderr, "[sim] no such app: %s\n", name);
    return false;
}

/* ============================== 布局转储 ============================== */

/* 取控件上的可见文本：label 取 text，textarea 取当前内容，
 * 其它控件（按钮/容器）返回空。用于无人值守断言界面内容。 */
std::string obj_text(lv_obj_t* obj) {
    if (!obj) return std::string();
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char* t = lv_label_get_text(obj);
        return t ? std::string(t) : std::string();
    }
    if (lv_obj_check_type(obj, &lv_textarea_class)) {
        const char* t = lv_textarea_get_text(obj);
        return t ? std::string(t) : std::string();
    }
    return std::string();
}

void dump_tree(lv_obj_t* obj, int depth) {
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    const char* cls = "obj";
    if (obj == lv_scr_act()) cls = "screen";

    /* 文本里可能带换行，转义成 \n 保证「一行一个控件」便于 grep */
    std::string shown;
    for (char c : obj_text(obj)) {
        if (c == '\n') {
            shown += "\\n";
        } else if (c >= 32) {
            shown += c;
        }
    }

    printf("[rect] %*s%s pos=(%d,%d) size=%dx%d%s", depth * 2, "", cls, (int)a.x1, (int)a.y1,
           (int)lv_area_get_width(&a), (int)lv_area_get_height(&a),
           lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) ? " [hidden]" : "");
    if (!shown.empty()) printf(" text=\"%s\"", shown.c_str());
    printf("\n");

    uint32_t n = lv_obj_get_child_cnt(obj);
    for (uint32_t i = 0; i < n; i++) dump_tree(lv_obj_get_child(obj, i), depth + 1);
}

void dump_layout() {
    App* cur = AppManager::instance().current();
    printf("[rect] atHome=%d current=%s depth=%d\n", (int)AppManager::instance().atHome(),
           cur ? cur->name() : "-", AppManager::instance().depth());
    dump_tree(lv_scr_act(), 0);
}

/* ============================== 快捷键 ============================== */

void handle_hotkeys(bool* quit) {
    const bool* keys = SDL_GetKeyboardState(nullptr);
    static bool prev[SDL_SCANCODE_COUNT] = {};

    auto pressed = [&](SDL_Scancode sc) {
        bool now   = keys[sc];
        bool was   = prev[sc];
        prev[sc]   = now;
        return now && !was;
    };

    if (pressed(SDL_SCANCODE_ESCAPE)) *quit = true;

    if (pressed(SDL_SCANCODE_R)) {
        sim::log_line("[sim] restart -> home");
        AppManager::instance().start(home_app());
    }

    if (pressed(SDL_SCANCODE_F1)) {
        bool on = !sim::board_output_enabled();
        sim::board_set_output(on);
        sim::log_line("[sim] 数控电源输出 %s（%.2fV / 假负载 %.0fΩ）", on ? "ON" : "OFF",
                      sim::board_output_volts(), sim::config().loadOhm);
    }

    if (pressed(SDL_SCANCODE_F2)) {
        bool on = !sim::ble_connected();
        sim::ble_set_connected(on);
        sim::log_line("[sim] BLE %s", on ? "已连接" : "已断开");
    }

    if (pressed(SDL_SCANCODE_F3)) {
        static int n = 0;
        char buf[64];
        snprintf(buf, sizeof(buf), "SIM-TX #%d 1234567890\n", ++n);
        sim::serial_inject(buf);
        sim::log_line("[sim] 串口注入: %s", buf);
    }

    if (pressed(SDL_SCANCODE_F4)) {
        sim::HwConfig& c = sim::config();
        static int stage = 0;
        stage            = (stage + 1) % 3;
        if (stage == 0) { c.adcFreqHz = 2.0;   c.adcAmplitude = 1500; }
        if (stage == 1) { c.adcFreqHz = 50.0;  c.adcAmplitude = 3000; }
        if (stage == 2) { c.adcFreqHz = 0.5;   c.adcAmplitude = 800;  }
        sim::log_line("[sim] 模拟输入 %.1fHz 幅度 %.0f", c.adcFreqHz, c.adcAmplitude);
    }

    if (pressed(SDL_SCANCODE_S)) {
        static int n = 0;
        char path[256];
        snprintf(path, sizeof(path), "sim/sdl/out/frame_%04d.bmp", ++n);
        hal::display::sim_screenshot(path);
    }

    if (pressed(SDL_SCANCODE_P)) dump_layout();

    /* 数字键 1..9：直接进对应 App（顺序同 app_registry） */
    const SDL_Scancode digits[9] = {SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,
                                    SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6,
                                    SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9};
    for (int i = 0; i < 9; i++) {
        if (pressed(digits[i])) {
            App* a = app_registry::apps[i + 1];
            if (a) {
                sim::log_line("[sim] -> %s", a->name());
                AppManager::instance().push(*a);
            }
        }
    }
}

} // namespace

/* ============================== 主循环 ============================== */

int main(int argc, char** argv) {
    parse_args(argc, argv);
    sim::config_from_env();
    sim::log_set_quiet(g_opt.quiet);

    /* ---- 与固件 setup() 对齐 ---- */
    /* 快进模式要在 display::init() 之前设好：init 里要据此决定是否开 vsync */
    hal::display::sim_set_fast_mode(g_opt.fast);
    hal::display::sim_set_target_fps(g_opt.fps);

    hal::buzzer::init();
    hal::display::init();

    AppManager::instance().registerService(&ina_service());
    AppManager::instance().registerService(&ble_uart_service());
    ina_service().begin();
    ble_uart_service().begin();

    if (g_opt.autopilot) sim_auto::load(g_opt.autopilot);

    if (g_opt.startApp) {
        goto_app(g_opt.startApp);
    } else {
        boot_then_home();
    }

    /* 固件里 loop() 每帧还做两件事：喂 1ms tick、分发 App/服务。
     * 仿真里 tick 由 hal::display::sim_pump() 按真实帧间隔喂，
     * 这里只保留 App 分发这一段，保证节奏与真机一致。 */
    bool quit  = false;
    int  frame = 0;
    while (!quit) {
        /* ---- 自动操作注入必须在 sim_pump() 之前 ----
         * 否则注入的触摸要等到下一帧才被 LVGL 读到，
         * 凭空多出一整帧（~16ms）的输入延迟。
         * 真实鼠标事件是在 sim_pump() 内部、lv_timer_handler() 之前处理的，
         * 所以 autopilot 也应该对齐这个时序。 */
        sim_auto::tick(frame, [](int x, int y, bool down) {
            hal::display::sim_set_touch(x, y, down);
        });
        sim_auto::tick_keys(frame, [](int k) {
            using hal::display::Key;
            hal::display::sim_push_key(k == 0 ? Key::RIGHT : (k == 1 ? Key::LEFT : Key::PUSH));
        });
        sim_auto::tick_swipe(
            frame,
            [](int x1, int y1, int x2, int y2, int steps) {
                hal::display::sim_swipe_begin(x1, y1, x2, y2, steps);
            },
            []() { return hal::display::sim_swipe_step(); });

        quit = !hal::display::sim_pump();
        if (quit) break;

        handle_hotkeys(&quit);
        AppManager::instance().loop();

        frame++;
        if (g_opt.shot && frame == g_opt.shotFrame) hal::display::sim_screenshot(g_opt.shot);
        if (g_opt.inject && frame == g_opt.injectAt) {
            sim::serial_inject(g_opt.inject);
            sim::serial_inject("\n");
        }
        if (g_opt.layoutAt > 0 && frame == g_opt.layoutAt) {
            App* cur = AppManager::instance().current();
            layout_check::run(cur ? cur->name() : "?");
        }
        if (g_opt.dumpAt > 0 && frame == g_opt.dumpAt) dump_layout();
        if (g_opt.frames > 0 && frame >= g_opt.frames) break;
    }

    if (g_opt.shot && frame < g_opt.shotFrame) hal::display::sim_screenshot(g_opt.shot);
    sim::log_line("[sim] exit after %d frames", frame);
    return 0;
}
