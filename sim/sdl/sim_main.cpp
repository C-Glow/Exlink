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
#include "app/catalog.h"
#include "services/ble_uart.h"
#include "services/ina.h"
#include "services/serial_router.h"
#include "hal/buzzer.h"
#include "hal/display.h"
#include "layout_check.h"
#include "sim_autopilot.h"
#include "sim_hw.h"
#include "assets/icons.h"
#include "hal/i2c_bus.h"
#include "hal/log.h"
#include "shell/wiring.h"

/* 固件日志默认写 UART0，仿真里 UART0 是「固件噪声」，会随 --quiet 一起消失。
 * 把输出槽接到控制台：自检脚本要在 boot.log 里断言启动链路。 */
static void fw_log_sink(const char* line, size_t len) {
    if (!line || len == 0) return;
    fwrite(line, 1, len, stdout);
    fflush(stdout);
}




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
    int         backAt     = -1;  /* 第 N 帧模拟「长按 PUSH 键返回」 */
    int         digitAt    = -1;  /* 第 N 帧按下数字键（配 --digit） */
    int         digit      = 0;   /* 1..8，对应 kAppCatalog[digit] */
    const char* inject     = nullptr;
    int         injectAt   = 20;
    bool        fast       = false;
    int         fps        = 60;
    const char* autopilot  = nullptr;
    bool        dumpMenu   = false; /* 打印主菜单合并视图（catalog 与真实菜单是否同步） */
    int         stealAt    = -1;   /* 第 N 帧把串口消费权交给 BLE 桥接（抢占） */
    int         pushAt     = -1;   /* 第 N 帧连续 push 超过深度上限，验证被钳住 */
    int         pushTimes  = 8;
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
        } else if (!strcmp(a, "--back-at") && i + 1 < argc) {
            g_opt.backAt = atoi(argv[++i]);
        } else if (!strcmp(a, "--digit-at") && i + 1 < argc) {
            g_opt.digitAt = atoi(argv[++i]);
        } else if (!strcmp(a, "--digit") && i + 1 < argc) {
            g_opt.digit = atoi(argv[++i]);
        } else if (!strcmp(a, "--dump-menu")) {
            g_opt.dumpMenu = true;
        } else if (!strcmp(a, "--steal-at") && i + 1 < argc) {
            g_opt.stealAt = atoi(argv[++i]);
        } else if (!strcmp(a, "--push-at") && i + 1 < argc) {
            g_opt.pushAt = atoi(argv[++i]);
        } else if (!strcmp(a, "--push-times") && i + 1 < argc) {
            g_opt.pushTimes = atoi(argv[++i]);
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
                "  --digit-at N      第 N 帧按下 --digit 指定的数字键\n"
                "  --digit K         数字键序号 1..8（落到 kAppCatalog[K]）\n"
                "  --dump-menu       打印主菜单项（label / 目标 AppId / 槽位）后退出\n"
                "  --steal-at N      第 N 帧把串口消费权抢给 BLE 桥接（验证互斥）\n"
                "  --push-at N       第 N 帧连续 push（配 --push-times，验证栈深钳位）\n"
                "  --fast            无人值守快进：关 vsync 尽快出帧（出图 / CI 用）\n"
                "  --fps N           目标帧率（默认 60；超过显示器刷新率会撕裂）\n"
                "  --quiet           不打印固件串口输出\n"
                "环境变量：EXLINK_LOAD_OHM / EXLINK_ADC_HZ / EXLINK_ADC_AMP / EXLINK_PCNT_HZ\n");
            exit(0);
        }
    }
}

/* ============================== 开机动画 ============================== */

/* 开机动画的简化版：只滑入图标。
 * 不复用 shell::boot::run() 是因为固件版有 2000ms 停留闸门，而快进模式
 * 下 LVGL 时基按真实帧间隔推进，几十帧内走不完 2s，截图会停在开机页。
 * 这里用动画自带 ready_cb 立即切主菜单，保证 --frames N 一定拍到主界面。 */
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
        AppManager::instance().start(AppId::Home);
    });
    lv_anim_start(&anim);
}

/* 按名字直接进某个 App（跳过开机动画，方便调单个界面） */
bool goto_app(const char* name) {
    if (!name || !*name) return false;
    AppManager::instance().start(AppId::Home);
    /* verify.sh 的 --app 传的就是 name()（如 "I2C SCAN"），按名字查表即可。 */
    const AppEntry* e = catalog_find_by_name(name);
    if (!e) {
        fprintf(stderr, "[sim] no such app: %s\n", name);
        return false;
    }
    if (e->id == AppId::Home) return true;
    AppManager::instance().push(e->id);
    return true;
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
    /* scr_cbs = 屏幕上的事件回调数量。用来验证 enableSwipeBack() 没有
     * 每次 push 都重复挂回调（正常应恒为 2：GESTURE + LONG_PRESSED）。 */
    lv_obj_t* scr = lv_scr_act();
    int scrCbs = (scr->spec_attr) ? (int)scr->spec_attr->event_dsc_cnt : 0;
    printf("[rect] atHome=%d current=%s depth=%d scr_cbs=%d\n",
           (int)AppManager::instance().atHome(), cur ? cur->name() : "-",
           AppManager::instance().depth(), scrCbs);
    dump_tree(lv_scr_act(), 0);
}

/* 打印主菜单合并视图。
 * 主菜单不再自带一张 App 表（旧 home_app 的 kMenu/kTargets 双真相源已删），
 * 全靠 catalog 的 menu_slot 排序生成，所以这里打印的就是主菜单真正渲染的项。
 * 少一条 / 槽位重复 / 目标 App 没了，都能从这份输出看出来。 */
void dump_menu() {
    int n = 0;
    const MenuEntry* items = catalog_menu_items(&n);
    printf("[menu] count=%d\n", n);
    for (int i = 0; i < n; i++) {
        const AppEntry* e = catalog_find(items[i].target);
        printf("[menu] slot=%d label=%s target=%s\n", (int)items[i].slot,
               items[i].label ? items[i].label : "-",
               e ? e->name : "-");
    }
}

/* ============================== 快捷键 ============================== */

/* 数字键 1..9 的落点：按 kAppCatalog 顺序（第 0 项是 Home）。
 * 越界防护收在这一个函数里，键盘路径和 --digit-at 测试路径共用同一份判定，
 * 避免出现「测的路径和跑的路径不是同一段代码」。 */
void enter_app_by_digit(int i) {
    /* 注册表第 0 项是 Home，数字键 1..9 落在这张表的下标 i+1 上。
     * 上界取 kAppCatalogCount（由表自身 sizeof 算出），加 App 时不必改这里。 */
    if (i < 0 || i + 1 >= kAppCatalogCount) {
        sim::log_line("[sim] digit %d out of range (apps=%d)", i + 1, kAppCatalogCount);
        return;
    }
    const AppEntry& e = kAppCatalog[i + 1];
    if (!e.factory) return;
    App* a = &e.factory();
    if (!a) return;
    sim::log_line("[sim] -> %s", a->name());
    AppManager::instance().push(e.id);
}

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
        AppManager::instance().start(AppId::Home);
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

    /* 数字键 1..9：直接进对应 App。顺序按 kAppCatalog：第 0 项是 Home，跳过它。 */
    constexpr int kDigits = 9;
    const SDL_Scancode digits[kDigits] = {SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,
                                          SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6,
                                          SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9};
    for (int i = 0; i < kDigits; i++) {
        if (pressed(digits[i])) enter_app_by_digit(i);
    }
}

} // namespace

/* ============================== 主循环 ============================== */

int main(int argc, char** argv) {
    parse_args(argc, argv);
    sim::config_from_env();
    sim::log_set_quiet(g_opt.quiet);
    hal::log::set_sink(&fw_log_sink);

    /* ---- 与固件 setup() 对齐 ---- */
    /* 快进模式要在 display::init() 之前设好：init 里要据此决定是否开 vsync */
    hal::display::sim_set_fast_mode(g_opt.fast);
    hal::display::sim_set_target_fps(g_opt.fps);

    hal::i2c_bus::ensure();
    hal::buzzer::init();
    hal::display::init();

    /* 复用外壳的装配逻辑：服务注册/启动顺序只有固件那一处真相源，
     * 否则仿真里跑通的启动序列和真机上的可能不是同一条。 */
    shell::wiring::init_services();

    if (g_opt.autopilot) sim_auto::load(g_opt.autopilot);

    if (g_opt.startApp) {
        goto_app(g_opt.startApp);
    } else {
        boot_then_home();
        if (g_opt.dumpMenu) {
            dump_menu();
            return 0;
        }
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
        /* 时间基准用仿真时钟：wall clock 在快进模式下会被压到 1/8，
         * 用 millis() 会让节流闸（采样/重试）慢 8 倍，数值断言就对不上。*/
        AppManager::instance().loop((uint32_t)sim::clock_ms());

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
        if (g_opt.digitAt > 0 && frame == g_opt.digitAt) {
            /* headless 下没有真实键盘状态，用这条路径覆盖数字键映射；
             * 落点与键盘路径同为 enter_app_by_digit()，测的就是跑的那段代码。 */
            enter_app_by_digit(g_opt.digit - 1);
        }
        if (g_opt.backAt > 0 && frame == g_opt.backAt) {
            /* 模拟固件的「长按 PUSH 键」：按键扫描代码发送自定义返回事件。
             * 走的是和真机完全相同的事件码，用来回归按键返回路径。 */
            lv_event_send(lv_scr_act(), EXLINK_EVENT_BACK_LONGPRESS, nullptr);
        }
        if (g_opt.stealAt > 0 && frame == g_opt.stealAt) {
            /* 模拟"用户在无线串口界面打开"：BLE 桥接后来者抢占。
             * 断言点在 uart_app 的 onLoop：抢走之后 textarea 不再增长。 */
            services::serial_router_claim(services::SerialConsumer::BleBridge);
            sim::log_line("[sim] serial owner -> %d", (int)services::serial_router_get());
        }
        if (g_opt.pushAt > 0 && frame == g_opt.pushAt) {
            /* 连按超过 kMaxDepth 次：栈必须被钳住，不能越界写 stack_[]。
             * 用 push 而不是手势，因为手势每次 pop 都要等松手，测不到深度上限。 */
            for (int i = 0; i < g_opt.pushTimes; i++) {
                AppManager::instance().push(AppId::I2c);
            }
            sim::log_line("[sim] pushed %d times, depth=%d", g_opt.pushTimes,
                          AppManager::instance().depth());
        }
        if (g_opt.dumpAt > 0 && frame == g_opt.dumpAt) dump_layout();
        if (g_opt.frames > 0 && frame >= g_opt.frames) break;
    }

    if (g_opt.shot && frame < g_opt.shotFrame) hal::display::sim_screenshot(g_opt.shot);
    /* 累计重绘像素：真机换算 SPI 时间用 0.4μs/像素（40MHz、16bpp）。
     * 满屏 320x240 = 76,800；主菜单面板 280x236 = 66,080。
     * verify.sh 靠这个数断言"拖动主菜单没有触发整块重绘"。 */
    printf("[perf] flushed_px=%llu frames=%d\n",
           (unsigned long long)hal::display::sim_flushed_px(), frame);
    sim::log_line("[sim] exit after %d frames", frame);
    return 0;
}
