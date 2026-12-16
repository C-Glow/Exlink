/**
 * @file hal_display_sdl.cpp
 * @brief Exlink PC 仿真的 display HAL 实现（SDL3 后端）。
 *
 * 与 src/hal/display.cpp 分工一致：注册 LVGL 显示驱动（320x240 / RGB565）、
 * 指针输入（鼠标当手指）与键盘输入（方向键 / 空格当三向按键）；区别仅在输出，
 * 真机推 TFT_eSPI，仿真把帧缓冲贴到 SDL 纹理。
 */
#include "hal/display.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "sim_hw.h"

namespace hal {
namespace display {

lv_indev_t* keypad_indev = nullptr;

namespace {

SDL_Window*   g_win     = nullptr;
SDL_Renderer* g_ren     = nullptr;
SDL_Texture*  g_tex     = nullptr;
int           g_scale   = 2;

// LVGL 每次只重绘脏区域，这里合成一整帧。
lv_color_t g_fb[SCREEN_W * SCREEN_H];

// 静态界面（无动画、无输入）时可跳过每帧 150KB 的纹理上传。
bool g_screenDirty = false;

// 累计重绘像素，verify.sh 用它断言某次交互没有触发整块重绘。
uint64_t g_flushedPx = 0;

// 无人值守跑帧时跳过事件等待，兼顾尽快出帧与避免空转。
bool g_skipEventWait = false;

// 无人值守快进模式：不等 vsync。
bool g_fastMode = false;

// 目标帧间隔（微秒），默认 60Hz，可用 --fps 调整。D3D11 窗口模式下 present
// 立即返回，必须自行限速，否则会飙到 197fps 并撕裂。
uint64_t g_frameBudgetUs = 1000000ull / 60ull;

// 绘制缓冲必须与 g_fb 分开：若共用，LVGL 先把脏区域画到缓冲起始处再 flush 回
// g_fb 对应坐标，源与目标重叠会造成错位重影。
static lv_color_t         g_draw_buf_mem[SCREEN_W * 40];
static lv_disp_draw_buf_t g_draw_buf;
static lv_disp_drv_t      g_disp_drv;
static lv_indev_drv_t     g_touch_drv;

// 输入状态：鼠标
int  g_touchX = 0;
int  g_touchY = 0;
bool g_touchDown = false;

// 单调墙钟（微秒），用于分段计时与输入延迟测量。
uint64_t now_us() {
    return SDL_GetTicksNS() / 1000ull;
}

/**
 * @brief 触摸事件队列中的单个事件。
 *
 * LVGL 8 的 indev 按 8ms 周期轮询，同一 16ms 帧内到达的多个事件会被合并成最后
 * 一个状态，快速点击（下+抬 < 16ms）会被吞掉。按下/抬起入队并每帧只消费一个，
 * 保证 LVGL 至少能看到完整的按下与抬起；自带到达时刻用于按事件计算输入延迟。
 */
struct TouchEvent {
    int      x, y;
    bool     down;
    uint64_t at;   ///< 到达时刻（now_us）
};
static constexpr int kTouchQueueSize = 16;
TouchEvent g_touchQueue[kTouchQueueSize];
int         g_tqHead = 0, g_tqTail = 0;

void push_touch(int x, int y, bool down) {
    int next = (g_tqTail + 1) % kTouchQueueSize;
    if (next == g_tqHead) return;  // 队列满，丢弃新事件。
    g_touchQueue[g_tqTail] = {x, y, down, now_us()};
    g_tqTail = next;
}

bool pop_touch(TouchEvent& out) {
    if (g_tqHead == g_tqTail) return false;
    out = g_touchQueue[g_tqHead];
    g_tqHead = (g_tqHead + 1) % kTouchQueueSize;
    return true;
}

// 输入状态：键盘（三向键映射）
uint32_t g_key = 0;
bool     g_keyDown = false;

// 一次按键脉冲（供脚本注入用）
uint32_t g_pulseKey = 0;
int      g_pulseFrames = 0;

// 流畅度还取决于「按下鼠标 → 界面响应」的延迟：
// 记录事件到达时刻与 LVGL 实际消费该事件时刻的差值。
uint64_t g_touchLagUs   = 0;   ///< 事件到 LVGL 读到的延迟
uint32_t g_touchLagN    = 0;   ///< 采样数
uint32_t g_touchLagMax = 0;    ///< 最大延迟

// 帧率不达标时需区分是 LVGL 绘制、纹理上传还是等待 vsync，故每帧分段计时。
struct FrameStats {
    uint32_t frames    = 0;
    uint32_t lvglUs    = 0;  ///< lv_timer_handler 累计
    uint32_t uploadUs  = 0;  ///< SDL_UpdateTexture 累计
    uint32_t presentUs = 0;  ///< RenderPresent 累计
    uint32_t eventUs   = 0;  ///< SDL_PollEvent 累计
    uint32_t totalUs   = 0;  ///< 整帧墙钟
    uint32_t minFrameUs = 0xFFFFFFFF;
    uint32_t maxFrameUs = 0;
    uint64_t lastReport = 0;
};
FrameStats g_stats;

// 每 2 秒输出一次统计。
void report_stats(bool final) {
    uint64_t t = SDL_GetTicks();
    if (!final && t - g_stats.lastReport < 2000) return;
    if (g_stats.lastReport && t - g_stats.lastReport < 1900) return;
    g_stats.lastReport = t;

    if (g_stats.frames == 0) return;
    double fps    = g_stats.totalUs ? (double)g_stats.frames * 1e6 / g_stats.totalUs : 0.0;
    double lvglPct = g_stats.totalUs ? (double)g_stats.lvglUs * 100.0 / g_stats.totalUs : 0.0;
    double uplPct  = g_stats.totalUs ? (double)g_stats.uploadUs * 100.0 / g_stats.totalUs : 0.0;
    double presPct = g_stats.totalUs ? (double)g_stats.presentUs * 100.0 / g_stats.totalUs : 0.0;
    double evtPct  = g_stats.totalUs ? (double)g_stats.eventUs * 100.0 / g_stats.totalUs : 0.0;
    double avgMs   = g_stats.totalUs / (double)g_stats.frames / 1000.0;
    double minMs   = g_stats.minFrameUs / 1000.0;
    double maxMs   = g_stats.maxFrameUs / 1000.0;

    printf("[perf] fps=%.1f avg=%.2fms min=%.2fms max=%.2fms | lvgl=%.1f%% upload=%.1f%% present=%.1f%% event=%.1f%%",
           fps, avgMs, minMs, maxMs, lvglPct, uplPct, presPct, evtPct);
    if (g_touchLagN) {
        printf(" | input-lag avg=%.1fms max=%.1fms (n=%u)",
               g_touchLagUs / (double)g_touchLagN / 1000.0, g_touchLagMax / 1000.0,
               (unsigned)g_touchLagN);
    }
    printf("\n");
    fflush(stdout);

    // 清零区间计数，便于分段观察趋势。
    g_stats.frames = 0;
    g_stats.lvglUs = g_stats.uploadUs = g_stats.presentUs = g_stats.eventUs = g_stats.totalUs = 0;
    g_stats.minFrameUs = 0xFFFFFFFF;
    g_stats.maxFrameUs = 0;
    g_touchLagUs = 0;
    g_touchLagN  = 0;
    g_touchLagMax = 0;
}

/// @brief 处理单个 SDL 事件。
/// @return 返回 false 表示要退出主循环。
bool handle_event(const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_EVENT_QUIT:
        return false;

    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (ev.button.button != SDL_BUTTON_LEFT) break;
        float lx = 0, ly = 0;
        SDL_RenderCoordinatesFromWindow(g_ren, ev.button.x, ev.button.y, &lx, &ly);
        sim_set_touch((int)lx, (int)ly, ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        break;
    }

    case SDL_EVENT_MOUSE_MOTION: {
        float lx = 0, ly = 0;
        SDL_RenderCoordinatesFromWindow(g_ren, ev.motion.x, ev.motion.y, &lx, &ly);
        sim_set_touch((int)lx, (int)ly, g_touchDown);
        break;
    }

    case SDL_EVENT_MOUSE_WHEEL: {
        // 滚轮映射为三向键的右/左，用于列表翻页。
        sim_push_key(ev.wheel.y > 0 ? Key::RIGHT : Key::LEFT);
        break;
    }

    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        bool down = (ev.type == SDL_EVENT_KEY_DOWN);
        if (!down && ev.key.repeat) break;
        switch (ev.key.key) {
        case SDLK_RIGHT:
        case SDLK_PAGEDOWN:
            g_key = LV_KEY_NEXT;  g_keyDown = down; break;
        case SDLK_LEFT:
        case SDLK_PAGEUP:
            g_key = LV_KEY_PREV;  g_keyDown = down; break;
        case SDLK_RETURN:
        case SDLK_SPACE:
            g_key = LV_KEY_ENTER; g_keyDown = down; break;
        default: break;  // 其余按键交给 sim_main 的全局快捷键。
        }
        break;
    }

    case SDL_EVENT_WINDOW_RESIZED:
        // 保持整数倍缩放，避免像素模糊。
        if (ev.window.data1 > 0 && ev.window.data2 > 0) {
            int s = ev.window.data1 / (int)SCREEN_W;
            if (s < 1) s = 1;
            if (s > 6) s = 6;
            g_scale = s;
        }
        break;

    default: break;
    }
    return true;
}

void flush_cb(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* px) {
    int w = area->x2 - area->x1 + 1;
    int h = area->y2 - area->y1 + 1;

    // 逐行判断边界并整行 memcpy，避免 320x240 每像素判断带来的 76800 次分支。
    if (area->x1 >= 0 && area->x2 < (int)SCREEN_W) {
        // 整块都在屏幕宽度内（常见情况）。
        for (int y = 0; y < h; y++) {
            int dy = area->y1 + y;
            if (dy < 0 || dy >= (int)SCREEN_H) {
                px += w;
                continue;
            }
            memcpy(&g_fb[dy * SCREEN_W + area->x1], px, (size_t)w * sizeof(lv_color_t));
            px += w;
        }
    } else {
        // 有横向溢出时裁剪后逐行拷贝。
        int x0 = area->x1 < 0 ? 0 : area->x1;
        int x1 = area->x2 >= (int)SCREEN_W ? (int)SCREEN_W - 1 : area->x2;
        int skip = x0 - area->x1;
        int copyW = (x1 >= x0) ? (x1 - x0 + 1) : 0;
        for (int y = 0; y < h; y++) {
            int dy = area->y1 + y;
            px += w;
            if (dy < 0 || dy >= (int)SCREEN_H || copyW <= 0) continue;
            memcpy(&g_fb[dy * SCREEN_W + x0], px + skip, (size_t)copyW * sizeof(lv_color_t));
        }
    }

    g_screenDirty = true;
    g_flushedPx += (uint64_t)w * (uint64_t)h;
    if (getenv("EXLINK_FLUSH_TRACE")) {
        printf("[flush] t=%u %dx%d area=(%d,%d)-(%d,%d)\n", (unsigned)lv_tick_get(), w, h, area->x1, area->y1, area->x2, area->y2);
    }
    lv_disp_flush_ready(drv);
}

// 滑动脚本：一次滑动 = 按下 → 若干次移动 → 松开。
// 必须在 touch_read_cb 中推进而非每帧一次：LVGL indev 每 8ms 读取，一帧 16ms
// 会调用两次 read_cb；若每帧只更新一次，第二次读到的 vect 为 0，indev_gesture()
// 会清零 gesture_sum，手势永远攒不到 gesture_limit 而被当成点击。
// 真机 CST816T 每次采样都能读到手指新位置，这里与真机保持一致。
struct SwipeState {
    int  fromX, fromY, toX, toY, steps;
    int  step;
    bool active;
};
static SwipeState g_swipe{};

static void swipe_advance() {
    if (!g_swipe.active) return;
    int t = g_swipe.step;
    if (t >= g_swipe.steps) {
        g_touchX    = g_swipe.toX;
        g_touchY    = g_swipe.toY;
        g_touchDown = false;
        g_swipe.active = false;
        return;
    }
    g_touchX    = g_swipe.fromX + (g_swipe.toX - g_swipe.fromX) * t / g_swipe.steps;
    g_touchY    = g_swipe.fromY + (g_swipe.toY - g_swipe.fromY) * t / g_swipe.steps;
    g_touchDown = true;
    g_swipe.step++;
}

void touch_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
    swipe_advance();  // 每次采样推进一小步，与真机一致。
    data->point.x = (lv_coord_t)g_touchX;
    data->point.y = (lv_coord_t)g_touchY;
    data->state   = g_touchDown ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

void keypad_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
    if (g_pulseFrames > 0) {
        // 脚本注入的短脉冲：按下 N 个读取周期后自动松开。
        data->state = LV_INDEV_STATE_PR;
        data->key   = g_pulseKey;
        if (--g_pulseFrames == 0) g_pulseKey = 0;
        return;
    }
    data->state = g_keyDown ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
    data->key   = g_key ? g_key : LV_KEY_ENTER;
}

} // namespace

// ------------------------------ 对外接口 ------------------------------

void init() {
    if (g_win) return;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "[sim] SDL_Init failed: %s\n", SDL_GetError());
        return;
    }

    g_win = SDL_CreateWindow("Exlink Sim 320x240", (int)SCREEN_W * g_scale,
                             (int)SCREEN_H * g_scale, SDL_WINDOW_RESIZABLE);
    if (!g_win) {
        fprintf(stderr, "[sim] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return;
    }

    // 显式优先 Direct3D11：让 SDL 自选可能落到不支持 vsync 的 software 渲染器，
    // SDL_SetRenderVSync 会静默失败，主循环空转到 120fps 且画面撕裂。
    const char* drivers[] = {"direct3d11", "opengl", nullptr};
    for (int i = 0; drivers[i]; i++) {
        g_ren = SDL_CreateRenderer(g_win, drivers[i]);
        if (g_ren) break;
    }
    if (!g_ren) {
        fprintf(stderr, "[sim] SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return;
    }
    const char* rname = SDL_GetRendererName(g_ren);
    // 快进模式（出图 / CI）关闭 vsync，否则 RenderPresent 等刷新率会拖慢出图。
    if (!SDL_SetRenderVSync(g_ren, g_fastMode ? 0 : 1)) {
        fprintf(stderr, "[sim] vsync not active (renderer=%s): %s\n", rname ? rname : "?",
                SDL_GetError());
    }
    sim::log_line("[sim] renderer=%s vsync=%s", rname ? rname : "?", g_fastMode ? "off" : "on");

    g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                              (int)SCREEN_W, (int)SCREEN_H);
    if (g_tex) SDL_SetTextureScaleMode(g_tex, SDL_SCALEMODE_NEAREST);

    memset(g_fb, 0, sizeof(g_fb));

    // 绘制缓冲用独立的 40 行小缓冲（真机也是 SCREEN_H/2），flush 时再合到 g_fb，
    // 以模拟 SPI 分块刷屏的行为。
    lv_init();
    lv_disp_draw_buf_init(&g_draw_buf, g_draw_buf_mem, nullptr,
                          SCREEN_W * 40);
    lv_disp_drv_init(&g_disp_drv);
    g_disp_drv.hor_res  = SCREEN_W;
    g_disp_drv.ver_res  = SCREEN_H;
    g_disp_drv.flush_cb = flush_cb;
    g_disp_drv.draw_buf = &g_draw_buf;
    lv_disp_drv_register(&g_disp_drv);

    // 指针输入：鼠标 = 手指。
    lv_indev_drv_init(&g_touch_drv);
    g_touch_drv.type    = LV_INDEV_TYPE_POINTER;
    g_touch_drv.read_cb = touch_read_cb;
    lv_indev_drv_register(&g_touch_drv);

    // 键盘输入：方向键 / 空格 = 三向按键。
    static lv_indev_drv_t key_drv;
    lv_indev_drv_init(&key_drv);
    key_drv.type    = LV_INDEV_TYPE_KEYPAD;
    key_drv.read_cb = keypad_read_cb;
    keypad_indev    = lv_indev_drv_register(&key_drv);

    sim::log_line("[sim] display ready %dx%d scale=%d", (int)SCREEN_W, (int)SCREEN_H, g_scale);
}

Key readKey() {
    if (g_keyDown) {
        if (g_key == LV_KEY_NEXT) return Key::RIGHT;
        if (g_key == LV_KEY_PREV) return Key::LEFT;
        if (g_key == LV_KEY_ENTER) return Key::PUSH;
    }
    return Key::NONE;
}

void sim_set_touch(int x, int y, bool down) {
    g_touchX    = x < 0 ? 0 : (x >= (int)SCREEN_W ? (int)SCREEN_W - 1 : x);
    g_touchY    = y < 0 ? 0 : (y >= (int)SCREEN_H ? (int)SCREEN_H - 1 : y);
    g_touchDown = down;
    // 入队以保证 LVGL 不会漏掉按下/抬起的中间状态。
    push_touch(g_touchX, g_touchY, down);
}

void sim_swipe_begin(int fromX, int fromY, int toX, int toY, int steps) {
    g_swipe = SwipeState{fromX, fromY, toX, toY, steps, 0, true};
    // 第一步：在起点按下。
    sim_set_touch(fromX, fromY, true);
    g_swipe.step = 1;
}

bool sim_swipe_step() {
    // 推进已移到 touch_read_cb（每次 LVGL 采样前进一步），这里只报告滑动是否进行中。
    return g_swipe.active;
}

void sim_swipe_right(int fromX, int fromY, int toX, int toY, int steps) {
    sim_swipe_begin(fromX, fromY, toX, toY, steps);
}

void sim_push_key(Key k) {
    switch (k) {
    case Key::RIGHT: g_pulseKey = LV_KEY_NEXT; break;
    case Key::LEFT:  g_pulseKey = LV_KEY_PREV; break;
    case Key::PUSH:  g_pulseKey = LV_KEY_ENTER; break;
    default:         g_pulseKey = 0; break;
    }
    g_pulseFrames = 3;
}

void sim_set_scale(int scale) {
    if (scale < 1) scale = 1;
    if (scale > 6) scale = 6;
    g_scale = scale;
    if (g_win) SDL_SetWindowSize(g_win, (int)SCREEN_W * g_scale, (int)SCREEN_H * g_scale);
}

int sim_scale() { return g_scale; }

void sim_set_fast_mode(bool on) {
    g_fastMode = on;
    sim::clock_set_fast(on);
}

void sim_set_target_fps(int fps) {
    if (fps < 10) fps = 10;
    if (fps > 500) fps = 500;
    g_frameBudgetUs = 1000000ull / (uint64_t)fps;
}

int sim_target_fps() {
    return (int)(1000000ull / g_frameBudgetUs);
}
bool sim_fast_mode() { return g_fastMode; }

void sim_screenshot(const char* path) {
    if (!path || !*path) return;
    SDL_Surface* surf = SDL_CreateSurfaceFrom((int)SCREEN_W, (int)SCREEN_H,
                                             SDL_PIXELFORMAT_RGB565, g_fb, (int)SCREEN_W * 2);
    if (!surf) {
        fprintf(stderr, "[sim] screenshot surface failed: %s\n", SDL_GetError());
        return;
    }
    if (SDL_SaveBMP(surf, path)) {
        sim::log_line("[sim] screenshot -> %s", path);
    } else {
        fprintf(stderr, "[sim] screenshot failed: %s\n", SDL_GetError());
    }
    SDL_DestroySurface(surf);
}

/// @brief 处理 SDL 事件、推进一帧 LVGL 并呈现，返回 false 表示收到退出事件。
bool sim_pump() {
    if (!g_win) return false;

    uint64_t frameStart = now_us();

    // 事件零延迟 + 帧尾节流：实测完全不等会到 197fps 且撕裂；等满一帧则输入延迟
    // 增加约 16ms。这里事件先用非阻塞 PollEvent 处理，present 后补齐到下一帧边界，
    // 在 D3D11 窗口模式 present 立即返回的情况下仍能贴合刷新率、不撕裂、不空转。
    uint64_t t0 = now_us();
    SDL_Event ev;
    if (!g_skipEventWait && !g_fastMode) {
        // 非阻塞取事件，有输入立刻处理以最小化延迟。
        while (SDL_PollEvent(&ev)) {
            if (!handle_event(ev)) return false;
        }
    }
    uint64_t t1 = now_us();

    // 每帧先消费一个触摸事件（避免按下/抬起同帧被合并），再跑 LVGL 定时器。
    // dt 用真实墙钟差值以保持动画/定时器时间轴；上限 50ms，避免窗口拖动或最小化
    // 后的长间隔让动画「瞬移」。
    TouchEvent te;
    if (pop_touch(te)) {
        g_touchX    = te.x;
        g_touchY    = te.y;
        g_touchDown = te.down;
        // 按事件自带时间戳计算输入延迟，而不是用最近一次移动的时间。
        uint64_t lag = now_us() - te.at;
        g_touchLagUs += (uint32_t)lag;
        g_touchLagN++;
        if (lag > g_touchLagMax) g_touchLagMax = (uint32_t)lag;
    }

    static uint32_t s_last = 0;
    uint32_t now = SDL_GetTicks();
    uint32_t dt  = s_last ? (now - s_last) : 16;
    if (dt > 50) dt = 50;
    s_last = now;
    // 快进模式真实耗时几乎为 0，固定 16ms 步进，否则 LVGL 定时器走不到，截图停在初始帧。
    if (g_fastMode) dt = 16;
    // 把帧时长记到虚拟时钟，让 PCNT / ADC 等按时间推进的模型照常工作。
    if (g_fastMode) sim::clock_advance(dt);
    lv_tick_inc(dt);
    lv_timer_handler();
    uint64_t t2 = now_us();

    // 仅当 LVGL 实际重绘过（flush_cb 置 g_screenDirty）才上传 150KB 的整帧纹理。
    if (g_tex && g_screenDirty) {
        g_screenDirty = false;
        SDL_UpdateTexture(g_tex, nullptr, g_fb, (int)SCREEN_W * 2);
    }
    uint64_t t3 = now_us();

    if (g_tex) {
        SDL_SetRenderDrawColor(g_ren, 18, 18, 18, 255);
        SDL_RenderClear(g_ren);
        SDL_RenderTexture(g_ren, g_tex, nullptr, nullptr);
        SDL_RenderPresent(g_ren);
    }
    uint64_t t4 = now_us();

    // 帧尾节流到目标帧间隔（默认 60Hz），避开 D3D11 present 立即返回导致的撕裂与空转；
    // 放在帧尾使帧首的事件处理不受等待影响。SDL_Delay 约 1ms 粒度，60Hz 下误差 <6%。
    if (!g_fastMode && !g_skipEventWait) {
        uint64_t spent = t4 - frameStart;
        if (spent < g_frameBudgetUs) {
            uint64_t remainMs = (g_frameBudgetUs - spent) / 1000;
            if (remainMs > 0) SDL_Delay((uint32_t)remainMs);
        }
    }
    uint64_t t5 = now_us();

    // 帧耗时统计。
    uint32_t frameUs = (uint32_t)(t5 - frameStart);
    g_stats.frames++;
    g_stats.eventUs   += (uint32_t)(t1 - t0);
    g_stats.lvglUs    += (uint32_t)(t2 - t1);
    g_stats.uploadUs  += (uint32_t)(t3 - t2);
    g_stats.presentUs += (uint32_t)(t4 - t3);
    g_stats.totalUs   += frameUs;
    if (frameUs < g_stats.minFrameUs) g_stats.minFrameUs = frameUs;
    if (frameUs > g_stats.maxFrameUs) g_stats.maxFrameUs = frameUs;
    report_stats(false);

    return true;
}

uint64_t sim_flushed_px() { return g_flushedPx; }
void sim_reset_flushed_px() { g_flushedPx = 0; }

} // namespace display
} // namespace hal
