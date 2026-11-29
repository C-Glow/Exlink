/**
 * 2048 游戏界面（手表式操作：直接在棋盘上滑动）
 *
 * 为什么这么接手势：屏幕级「向右滑 = 返回」由 AppManager 绑在 lv_scr_act 上，
 * 它的 pressing_cb 还会在纵向位移超过 12px 时 lv_indev_wait_release() 吞掉整次触摸。
 * 所以滑动手势由棋盘自己接管：回调挂在棋盘 frame（屏幕的子对象）上，同一帧里
 * 子对象先于屏幕执行，只要判定阈值比 12px 小，纵向滑动就由棋盘抢先吃掉；
 * 判定成立后立刻 wait_release，LVGL 便不再派发 GESTURE，右滑不会被当成退出。
 * 返回有三条路：右侧 BACK 按钮（发按键扫描同一个返回事件）、长按 PUSH 键、
 * 或在棋盘外的空白处右滑。
 *
 * 16 个格子在 onEnter 里一次建好，之后只改背景色和文字，不重建控件：
 * ST7789 走 40MHz SPI，整屏重绘一帧就是 26ms 量级，重建等于自找掉帧。
 */
#include "game2048_app.h"

#include <Arduino.h>
#include <stdio.h>

#include "domain/game2048.h"
#include "hal/input_events.h"

using domain::Dir;
using domain::Game2048;

namespace {

constexpr uint32_t kColorBg     = 0x0B1220;
constexpr uint32_t kColorFrame  = 0x101825;   // 棋盘外框（比空格更暗，像一圈边框）
constexpr uint32_t kColorEmpty  = 0x1A2230;   // 空格
constexpr uint32_t kColorTitle  = 0x38BDF8;
constexpr uint32_t kColorHint   = 0x7C8CA0;   // 次要文字（SCORE / BEST 标签）
constexpr uint32_t kColorValue  = 0xE8F1FF;

/* 横向 320x240 的常理排法：棋盘占左边整块（画面主体），右侧一列放 HUD。
 *
 * 安全区来自实机标尺测量（10px 色带刻度，见 docs 里的测量结论）：
 * 四边白色边框只有上下看得见，左右都被机壳压掉 —— 右边界落在 290-299 之间、
 * 左边界落在 20-29 之间（画到 312 时 NEW 右边框被切、画到 302 时也不再完整）。
 * 故所有内容只画在 x∈[26,284]、y∈[8,232] 内；帧缓冲仍是 320x240，
 * 面板横向可用宽度约 270px，多出来的列本来就照不到。
 * 棋盘：4*42 + 3*4 = 180，外加 3px 内边距 = 186 → 外框 (26,16) 186x186。 */
constexpr int kSafeL = 26, kSafeR = 284, kSafeT = 16;   // 机壳窗口内沿
constexpr int kCellSz   = 42;
constexpr int kCellGap  = 4;
constexpr int kBoardX   = kSafeL + 3;         // 首格左上角
constexpr int kBoardY   = kSafeT + 3;
constexpr int kFramePad = 3;                  // 外框与格子之间的内边距
constexpr int kHudX     = 220;                // 右侧信息列
constexpr int kHudW     = 64;                 // 220+64 = 284，贴安全区右沿

/* 滑动判定阈值（切比雪夫距离）。必须小于 AppManager 的 kTapSlopPx=12：
 * 最坏情况 dx=8,dy=9 的欧氏距离已到 12.04，会被屏幕的 pressing_cb 先吞掉，
 * 所以取 8 保证每一帧都抢在它前面完成判定。 */
constexpr int kSwipeMin = 8;

/* 最高分只放在进程内 static：本工程没有 NVS 写入路径，掉电即清，
 * 与「进 App 就算一局」的定位一致，不引额外的存储依赖。 */
uint32_t g_best = 0;

inline int cell_x(int col) { return kBoardX + col * (kCellSz + kCellGap); }
inline int cell_y(int row) { return kBoardY + row * (kCellSz + kCellGap); }

/** 块色随数值递进：越大越亮，2048 之后统一用红色表示"已超纲"。 */
inline uint32_t tile_color(uint32_t v) {
    switch (v) {
    case 0:    return kColorEmpty;
    case 2:    return 0x2A3B52;
    case 4:    return 0x31507A;
    case 8:    return 0x1F6FA8;
    case 16:   return 0x1E8C8C;
    case 32:   return 0x21975A;
    case 64:   return 0x6F9E1F;
    case 128:  return 0xB8860B;
    case 256:  return 0xD97706;
    case 512:  return 0xDC5A2B;
    case 1024: return 0xC2410C;
    case 2048: return 0xF5B301;
    default:   return 0xE0403A;
    }
}

/** 字号按位数收：42px 格子里 4 位数用 16 号也会顶到边，故再收一档。 */
inline const lv_font_t* tile_font(uint32_t v) {
    if (v < 100) return &lv_font_montserrat_22;
    if (v < 1000) return &lv_font_montserrat_18;
    return &lv_font_montserrat_14;
}

class Game2048App : public App {
public:
    const char* name() const override { return "2048"; }

    void onEnter() override {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(kColorBg), 0);
        lv_obj_set_style_pad_all(lv_scr_act(), 0, 0);

        init_styles();
        build_header();
        build_board();
        build_overlay();
        new_game();
    }

    void onExit() override {}   // 界面由框架 lv_obj_clean，无 timer 可删

    // 静态盘面，只有滑动才变，不需要每帧刷新
    void onLoop(uint32_t) override {}

    static Game2048App& instance() { static Game2048App app; return app; }

private:
    static void init_styles() {
        lv_style_init(&s_btn_);
        lv_style_set_bg_color(&s_btn_, lv_color_hex(0x1E3A5F));
        lv_style_set_bg_opa(&s_btn_, LV_OPA_COVER);
        lv_style_set_border_color(&s_btn_, lv_color_hex(0x2F5C8F));
        lv_style_set_border_width(&s_btn_, 1);
        lv_style_set_radius(&s_btn_, 6);
        lv_style_set_pad_all(&s_btn_, 0);
        lv_style_set_shadow_width(&s_btn_, 0);
        lv_style_set_outline_width(&s_btn_, 0);

        lv_style_init(&s_btn_press_);
        lv_style_set_bg_color(&s_btn_press_, lv_color_hex(0x2563EB));
        lv_style_set_border_color(&s_btn_press_, lv_color_hex(0x60A5FA));
    }

    void build_header() {
        /* 右侧列自上而下：标题 / SCORE / BEST / NEW / 状态。
         * 每块都给出显式高度，避免自动高度撑出去压到下一块。 */
        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "2048");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(kColorTitle), 0);
        lv_obj_set_pos(title, kHudX, 14);

        make_caption("SCORE", kHudX, 44, 14);
        scoreLbl_ = make_number(kHudX, 58);
        make_caption("BEST", kHudX, 86, 14);
        bestLbl_ = make_number(kHudX, 100);

        lv_obj_t* newBtn = make_button(kHudX, 128, kHudW, 26, "NEW", &lv_font_montserrat_14);
        lv_obj_add_event_cb(newBtn, new_cb, LV_EVENT_CLICKED, nullptr);

        /* 棋盘占满左侧，屏幕上没剩多少空白可以右滑返回，长按 PUSH 也不直观，
         * 所以给一个显式 BACK。它发的是按键扫描用的同一个返回事件，
         * pop 由 AppManager 统一执行（分层规则 R4：App 层不碰 AppManager）。 */
        lv_obj_t* backBtn = make_button(kHudX, 160, kHudW, 26, "BACK", &lv_font_montserrat_12);
        lv_obj_add_event_cb(backBtn, back_cb, LV_EVENT_CLICKED, nullptr);

        statusLbl_ = lv_label_create(lv_scr_act());
        lv_obj_set_size(statusLbl_, kHudW, 16);
        lv_label_set_text(statusLbl_, "");
        lv_label_set_long_mode(statusLbl_, LV_LABEL_LONG_CLIP);
        lv_obj_set_style_text_align(statusLbl_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(statusLbl_, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(statusLbl_, lv_color_hex(kColorHint), 0);
        lv_obj_set_pos(statusLbl_, kHudX, 194);
    }

    void make_caption(const char* text, int x, int y, int h) {
        lv_obj_t* lbl = lv_label_create(lv_scr_act());
        lv_obj_set_size(lbl, kHudW, h);
        lv_label_set_text(lbl, text);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(kColorHint), 0);
        lv_obj_set_pos(lbl, x, y);
    }

    lv_obj_t* make_number(int x, int y) {
        lv_obj_t* lbl = lv_label_create(lv_scr_act());
        lv_label_set_text(lbl, "0");
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_18, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(kColorValue), 0);
        lv_obj_set_size(lbl, kHudW, 22);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
        lv_obj_set_pos(lbl, x, y);
        return lbl;
    }

    void build_board() {
        /* 外框比格子各外扩 kFramePad，(26,16) 186x186 → 右 212、底 202。 */
        lv_obj_t* frame = lv_obj_create(lv_scr_act());
        lv_obj_remove_style_all(frame);
        lv_obj_set_size(frame, 4 * kCellSz + 3 * kCellGap + 2 * kFramePad,
                       4 * kCellSz + 3 * kCellGap + 2 * kFramePad);
        lv_obj_set_pos(frame, kBoardX - kFramePad, kBoardY - kFramePad);
        lv_obj_set_style_bg_color(frame, lv_color_hex(kColorFrame), 0);
        lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(frame, 8, 0);
        lv_obj_set_style_pad_all(frame, 0, 0);
        lv_obj_clear_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
        /* 必须保持 CLICKABLE：PRESSED/PRESSING 只会派发给命中的可点击对象，
         * 整块棋盘的手势全靠它当落点（格子本身不可点，触摸直接落到外框）。 */
        lv_obj_add_event_cb(frame, press_cb, LV_EVENT_PRESSED, nullptr);
        lv_obj_add_event_cb(frame, pressing_cb, LV_EVENT_PRESSING, nullptr);

        for (int r = 0; r < Game2048::kSize; r++) {
            for (int c = 0; c < Game2048::kSize; c++) {
                const int i = r * Game2048::kSize + c;

                lv_obj_t* cell = lv_obj_create(lv_scr_act());
                lv_obj_remove_style_all(cell);
                lv_obj_set_size(cell, kCellSz, kCellSz);
                lv_obj_set_pos(cell, cell_x(c), cell_y(r));
                lv_obj_set_style_radius(cell, 6, 0);
                lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(cell, lv_color_hex(kColorEmpty), 0);
                lv_obj_set_style_pad_all(cell, 0, 0);
                lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
                // 格子不可点：触摸要穿透到下层的棋盘外框，滑动手势才接得到
                lv_obj_clear_flag(cell, LV_OBJ_FLAG_CLICKABLE);

                lv_obj_t* lbl = lv_label_create(cell);
                lv_obj_set_size(lbl, kCellSz, 26);
                lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_set_style_text_color(lbl, lv_color_hex(kColorValue), 0);
                lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
                lv_label_set_text(lbl, "");
                lv_obj_center(lbl);

                cells_[i]  = cell;
                labels_[i] = lbl;
            }
        }
    }

    /** 死局蒙层：盖住棋盘，点一下重开。平时 hidden，不参与命中测试。 */
    void build_overlay() {
        const int side = 4 * kCellSz + 3 * kCellGap + 2 * kFramePad;
        overPanel_ = lv_obj_create(lv_scr_act());
        lv_obj_remove_style_all(overPanel_);
        lv_obj_set_size(overPanel_, side, side);
        lv_obj_set_pos(overPanel_, kBoardX - kFramePad, kBoardY - kFramePad);
        lv_obj_set_style_bg_color(overPanel_, lv_color_hex(kColorBg), 0);
        lv_obj_set_style_bg_opa(overPanel_, 236, 0);
        lv_obj_set_style_radius(overPanel_, 8, 0);
        lv_obj_clear_flag(overPanel_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(overPanel_, new_cb, LV_EVENT_CLICKED, nullptr);

        lv_obj_t* t = lv_label_create(overPanel_);
        lv_label_set_text(t, "GAME OVER");
        lv_obj_set_style_text_font(t, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(t, lv_color_hex(0xF87171), 0);
        lv_obj_align(t, LV_ALIGN_CENTER, 0, -22);

        overScoreLbl_ = lv_label_create(overPanel_);
        lv_label_set_text(overScoreLbl_, "SCORE 0");
        lv_obj_set_style_text_font(overScoreLbl_, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(overScoreLbl_, lv_color_hex(0xE2ECFA), 0);
        lv_obj_align(overScoreLbl_, LV_ALIGN_CENTER, 0, 4);

        lv_obj_t* hint = lv_label_create(overPanel_);
        lv_label_set_text(hint, "TAP TO RESTART");
        lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(hint, lv_color_hex(kColorHint), 0);
        lv_obj_align(hint, LV_ALIGN_CENTER, 0, 30);

        lv_obj_add_flag(overPanel_, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_t* make_button(int x, int y, int w, int h, const char* text, const lv_font_t* font) {
        lv_obj_t* btn = lv_obj_create(lv_scr_act());
        lv_obj_remove_style_all(btn);
        lv_obj_add_style(btn, &s_btn_, 0);
        lv_obj_add_style(btn, &s_btn_press_, LV_STATE_PRESSED);
        lv_obj_set_size(btn, w, h);
        lv_obj_set_pos(btn, x, y);
        lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text(lbl, text);
        lv_obj_set_style_text_font(lbl, font, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xCBD5E1), 0);
        lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_center(lbl);
        return btn;
    }

    void new_game() {
        /* seed 混一个常量：毫秒数在开机的头几帧很接近，纯用它做种子
         * 会让连续几次"重开"撞到同一盘面。 */
        game_.reset((uint32_t)millis() ^ 0xA5A5A5A5u);
        score_ = 0;
        swipeConsumed_ = true;   // 上一次触摸可能还停在棋盘上，别让它接着算位移
        // 0xFFFFFFFF 是不可能出现的格值，用它做哨兵保证首帧整盘重画
        for (int i = 0; i < Game2048::kCells; i++) shown_[i] = 0xFFFFFFFFu;
        refresh();
    }

    void step(Dir dir) {
        game_.move(dir);
        score_ = game_.score();
        if (score_ > g_best) g_best = score_;
        refresh();
    }

    void refresh() {
        for (int i = 0; i < Game2048::kCells; i++) {
            const uint32_t v = game_.at(i / Game2048::kSize, i % Game2048::kSize);
            if (v == shown_[i]) continue;   // 值没变就别碰控件，省一次重绘
            shown_[i] = v;

            lv_obj_set_style_bg_color(cells_[i], lv_color_hex(tile_color(v)), 0);
            lv_obj_t* lbl = labels_[i];
            lv_obj_set_style_text_font(lbl, tile_font(v), 0);
            lv_obj_set_style_text_color(lbl, lv_color_hex(v <= 4 ? 0xE2ECFA : 0xFFFFFF), 0);
            if (v == 0) {
                lv_label_set_text(lbl, "");
            } else {
                char buf[8];
                snprintf(buf, sizeof(buf), "%u", (unsigned)v);
                lv_label_set_text(lbl, buf);
            }
        }

        char buf[12];
        snprintf(buf, sizeof(buf), "%u", (unsigned)score_);
        lv_label_set_text(scoreLbl_, buf);
        snprintf(buf, sizeof(buf), "%u", (unsigned)g_best);
        lv_label_set_text(bestLbl_, buf);

        const char* hint = "SWIPE";
        uint32_t hintColor = kColorHint;
        if (game_.over()) {
            hint = "";
        } else if (game_.won()) {
            hint = "2048!";
            hintColor = 0xF5B301;
        }
        lv_label_set_text(statusLbl_, hint);
        lv_obj_set_style_text_color(statusLbl_, lv_color_hex(hintColor), 0);

        /* 死局：弹蒙层并显示本局分数，点蒙层即重开（NEW 按钮同样有效）。 */
        if (game_.over()) {
            char b[24];
            snprintf(b, sizeof(b), "SCORE %u", (unsigned)score_);
            lv_label_set_text(overScoreLbl_, b);
            lv_obj_clear_flag(overPanel_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(overPanel_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    /** 按下时记住起点；同一次触摸里只要没判过方向，就每帧看总位移。 */
    static void press_cb(lv_event_t*) {
        Game2048App& self = instance();
        lv_indev_t* indev = lv_indev_get_act();
        if (indev == nullptr) return;
        lv_indev_get_point(indev, &self.swipeStart_);
        self.swipeConsumed_ = false;
    }

    static void pressing_cb(lv_event_t*) {
        Game2048App& self = instance();
        if (self.swipeConsumed_) return;

        lv_indev_t* indev = lv_indev_get_act();
        if (indev == nullptr) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);

        const int32_t dx = p.x - self.swipeStart_.x;
        const int32_t dy = p.y - self.swipeStart_.y;
        const int32_t ax = dx < 0 ? -dx : dx;
        const int32_t ay = dy < 0 ? -dy : dy;
        if ((ax > ay ? ax : ay) < kSwipeMin) return;   // 还在抖动范围内，等下一帧

        self.swipeConsumed_ = true;
        if (ax >= ay) {
            self.step(dx > 0 ? Dir::Right : Dir::Left);
        } else {
            self.step(dy > 0 ? Dir::Down : Dir::Up);
        }
        /* 吞掉本次触摸：否则抬手时 LVGL 仍会补发 GESTURE，
         * 屏幕的返回手势就会把这一次右滑当成"退出"。 */
        lv_indev_wait_release(indev);
    }

    static void new_cb(lv_event_t*) { instance().new_game(); }

    /** 借用按键扫描的返回事件，交给 AppManager 统一 pop。 */
    static void back_cb(lv_event_t*) {
        (void)lv_event_send(lv_scr_act(), EXLINK_EVENT_BACK_LONGPRESS, nullptr);
    }

    Game2048 game_;
    uint32_t  score_ = 0;
    uint32_t  shown_[Game2048::kCells] = {};
    lv_obj_t* cells_[Game2048::kCells] = {};
    lv_obj_t* labels_[Game2048::kCells] = {};
    lv_obj_t* scoreLbl_  = nullptr;
    lv_obj_t* bestLbl_   = nullptr;
    lv_obj_t* statusLbl_ = nullptr;
    lv_obj_t* overPanel_ = nullptr;
    lv_obj_t* overScoreLbl_ = nullptr;
    lv_point_t swipeStart_ = {};
    bool swipeConsumed_ = true;

    inline static lv_style_t s_btn_{};
    inline static lv_style_t s_btn_press_{};
};

} // namespace

App& game2048_app() { return Game2048App::instance(); }
