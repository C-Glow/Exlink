#include "settings_app.h"

#include <new>

#include "app/app_context.h"
#include "app/catalog.h"
#include "hal/buzzer.h"
#include "hal/input_events.h"
#include "hal/pins.h"
#include "services/settings.h"
#include "ui/ui.h"

namespace {

using ui::ButtonKind;

// 四张卡片共用同一套栅格：左右与主菜单/其它页面留白一致，右侧按钮统一内缩 10px。
constexpr int kCardX = 26;
constexpr int kCardW = 258;
constexpr int kCardH = 38;
constexpr int kCardY0 = 45;
constexpr int kCardStep = 42;   ///< 卡片步进 = 卡高 38 + 间隙 4，给底部 OTA 按钮留出完整边距
constexpr int kCardPadX = 14;   ///< 卡片内文字左边距
constexpr int kRightPad = 10;   ///< 卡片内按钮右边距
constexpr int kBtnH = 32;
constexpr int kBtnY = (kCardH - kBtnH) / 2;
constexpr int kToggleW = 68;
constexpr int kVolBtnW = 44;
constexpr int kVolGap = 6;
// 音量分段右缘与开关/复位按钮右缘对齐：3 档按钮 + 2 个间隙占 144px。
constexpr int kVolX0 = kCardW - kRightPad - (kVolBtnW * 3 + kVolGap * 2);
constexpr int kLayoutBtnW = 68;
constexpr int kLayoutGap = 6;
// 布局分段右缘与开关/复位按钮右缘对齐：2 个按钮 + 1 个间隙占 142px。
constexpr int kLayoutX0 = kCardW - kRightPad - (kLayoutBtnW * 2 + kLayoutGap);
constexpr int kResetW = 68;
constexpr int kFooterY = 219;   ///< 页脚行与按钮垂直居中；按钮底缘 237，距屏幕下缘 3px

class SettingsApp : public App {
public:
    const char* name() const override { return "Settings"; }
    void set_context(const AppContext* ctx) override { ctx_ = ctx; }

    void onEnter() override {
        ui::apply_screen(lv_scr_act());
        build_header();
        build_beep_card();
        build_volume_card();
        build_layout_card();
        build_reset_card();
        build_footer();
        // 每次进入都按服务当前值刷新，保证离开再进入、或别处改动后按钮状态一致。
        sync_toggle();
        sync_volume();
        sync_layout();
    }

    void onExit() override {}   // 界面由框架清理，设置已由服务即时保存
    void onLoop(uint32_t) override {}

private:
    static lv_obj_t* make_card(int y) {
        lv_obj_t* card = lv_obj_create(lv_scr_act());
        lv_obj_remove_style_all(card);   // 去掉默认内边距，内部按卡片坐标精确摆放
        lv_obj_set_size(card, kCardW, kCardH);
        lv_obj_set_pos(card, kCardX, y);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(card, lv_color_hex(ui::color::kSurface), 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(ui::color::kBorder), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_radius(card, 12, 0);
        return card;
    }

    static lv_obj_t* make_caption(lv_obj_t* parent, const char* text) {
        lv_obj_t* lbl = lv_label_create(parent);
        lv_label_set_text(lbl, text);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_18, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(ui::color::kText), 0);
        return lbl;
    }

    void build_header() {
        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "Settings");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(ui::color::kText), 0);
        lv_obj_set_pos(title, kCardX, 8);

        // 与 2048 相同的显式返回：发出按键扫描使用的返回事件，由 AppManager 统一 pop。
        lv_obj_t* back = ui::make_button(lv_scr_act(), "BACK", &lv_font_montserrat_12, 68, 32,
                                         ButtonKind::kGhost);
        lv_obj_set_pos(back, kCardX + kCardW - 68, 10);
        lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, nullptr);
    }

    void build_beep_card() {
        lv_obj_t* card = make_card(kCardY0);
        lv_obj_t* lbl = make_caption(card, "Key Beep");
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, kCardPadX, 0);

        toggleBtn_ = ui::make_button(card, "ON", &lv_font_montserrat_16, kToggleW, kBtnH,
                                     ButtonKind::kSuccess);
        lv_obj_set_pos(toggleBtn_, kCardW - kToggleW - kRightPad, kBtnY);
        lv_obj_add_event_cb(toggleBtn_, beep_toggle_cb, LV_EVENT_CLICKED, this);
    }

    void build_volume_card() {
        lv_obj_t* card = make_card(kCardY0 + kCardStep);
        lv_obj_t* lbl = make_caption(card, "Volume");
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, kCardPadX, 0);

        for (int i = 0; i < (int)domain::kBeepVolumeCount; i++) {
            lv_obj_t* btn = ui::make_button(card, domain::beep_volume_name((domain::BeepVolume)i),
                                            &lv_font_montserrat_12, kVolBtnW, kBtnH, ButtonKind::kGhost);
            lv_obj_set_pos(btn, kVolX0 + i * (kVolBtnW + kVolGap), kBtnY);
            lv_obj_add_event_cb(btn, volume_cb, LV_EVENT_CLICKED, this);
            volumeBtns_[i] = btn;
        }
    }

    void build_reset_card() {
        lv_obj_t* card = make_card(kCardY0 + 3 * kCardStep);
        lv_obj_t* lbl = make_caption(card, "Reset Defaults");
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, kCardPadX, 0);

        lv_obj_t* btn = ui::make_button(card, "RESET", &lv_font_montserrat_12, kResetW, kBtnH,
                                        ButtonKind::kGhost);
        ui::set_button_text_color(btn, ui::color::kWarning);   // 恢复默认会用琥珀色提示
        lv_obj_set_pos(btn, kCardW - kResetW - kRightPad, kBtnY);
        lv_obj_add_event_cb(btn, reset_cb, LV_EVENT_CLICKED, this);
    }

    void build_layout_card() {
        lv_obj_t* card = make_card(kCardY0 + 2 * kCardStep);
        lv_obj_t* lbl = make_caption(card, "Layout");
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, kCardPadX, 0);

        for (int i = 0; i < (int)domain::kHomeLayoutCount; i++) {
            lv_obj_t* btn = ui::make_button(card, domain::home_layout_name((domain::HomeLayout)i),
                                            &lv_font_montserrat_12, kLayoutBtnW, kBtnH,
                                            ButtonKind::kGhost);
            lv_obj_set_pos(btn, kLayoutX0 + i * (kLayoutBtnW + kLayoutGap), kBtnY);
            lv_obj_add_event_cb(btn, layout_cb, LV_EVENT_CLICKED, this);
            layoutBtns_[i] = btn;
        }
    }

    void build_footer() {
        lv_obj_t* hint = lv_label_create(lv_scr_act());
        lv_label_set_text(hint, "Saved automatically");
        lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(hint, lv_color_hex(ui::color::kTextMuted), 0);
        lv_obj_set_pos(hint, kCardX, kFooterY);

        lv_obj_t* otaBtn = ui::make_button(lv_scr_act(), "OTA Upgrade", &lv_font_montserrat_12, 90,
                                           24, ButtonKind::kGhost);
        lv_obj_set_pos(otaBtn, kCardX + kCardW - 90, kFooterY - 6);
        lv_obj_add_event_cb(otaBtn, ota_cb, LV_EVENT_CLICKED, this);
    }

    void sync_toggle() {
        const bool on = services::settings().key_beep();
        ui::set_button_kind(toggleBtn_, on ? ButtonKind::kSuccess : ButtonKind::kGhost);
        lv_obj_t* lbl = lv_obj_get_child(toggleBtn_, 0);
        if (lbl) lv_label_set_text(lbl, on ? "ON" : "OFF");
    }

    void sync_volume() {
        const domain::BeepVolume cur = services::settings().beep_volume();
        for (int i = 0; i < (int)domain::kBeepVolumeCount; i++) {
            const bool selected = (domain::BeepVolume)i == cur;
            ui::set_button_kind(volumeBtns_[i], selected ? ButtonKind::kPrimary : ButtonKind::kGhost);
        }
    }

    void sync_layout() {
        const domain::HomeLayout cur = services::settings().home_layout();
        for (int i = 0; i < (int)domain::kHomeLayoutCount; i++) {
            const bool selected = (domain::HomeLayout)i == cur;
            ui::set_button_kind(layoutBtns_[i], selected ? ButtonKind::kPrimary : ButtonKind::kGhost);
        }
    }

    static void back_cb(lv_event_t*) {
        (void)lv_event_send(lv_scr_act(), EXLINK_EVENT_BACK_LONGPRESS, nullptr);
    }

    static void ota_cb(lv_event_t* e) {
        SettingsApp* self = static_cast<SettingsApp*>(lv_event_get_user_data(e));
        if (!self || !self->ctx_ || !self->ctx_->nav.push) return;
        self->ctx_->nav.push((uint8_t)AppId::Ota, self->ctx_->self);
    }

    static void beep_toggle_cb(lv_event_t* e) {
        SettingsApp* self = static_cast<SettingsApp*>(lv_event_get_user_data(e));
        const bool on = !services::settings().key_beep();
        services::settings().set_key_beep(on);
        self->sync_toggle();
        // 开启时立刻按当前音量试响一次；关闭已由服务静音，不再发声。
        if (on) hal::buzzer::beep(hal::pins::BEEP_MS);
    }

    static void volume_cb(lv_event_t* e) {
        SettingsApp* self = static_cast<SettingsApp*>(lv_event_get_user_data(e));
        lv_obj_t* target = lv_event_get_target(e);
        for (int i = 0; i < (int)domain::kBeepVolumeCount; i++) {
            if (self->volumeBtns_[i] == target) {
                self->select_volume((domain::BeepVolume)i);
                return;
            }
        }
    }

    static void reset_cb(lv_event_t* e) {
        SettingsApp* self = static_cast<SettingsApp*>(lv_event_get_user_data(e));
        services::settings().reset_defaults();
        self->sync_toggle();
        self->sync_volume();
        self->sync_layout();
        hal::buzzer::beep(hal::pins::BEEP_MS);   // 默认提示音为开，复位后试响确认
    }

    static void layout_cb(lv_event_t* e) {
        SettingsApp* self = static_cast<SettingsApp*>(lv_event_get_user_data(e));
        lv_obj_t* target = lv_event_get_target(e);
        for (int i = 0; i < (int)domain::kHomeLayoutCount; i++) {
            if (self->layoutBtns_[i] == target) {
                services::settings().set_home_layout((domain::HomeLayout)i);
                self->sync_layout();
                return;
            }
        }
    }

    void select_volume(domain::BeepVolume v) {
        services::settings().set_beep_volume(v);
        sync_volume();
        // 重按当前档位也试响，方便用户对比；提示音关闭时只保存档位。
        if (services::settings().key_beep()) hal::buzzer::beep(hal::pins::BEEP_MS);
    }

    lv_obj_t* toggleBtn_ = nullptr;
    lv_obj_t* volumeBtns_[domain::kBeepVolumeCount] = {};
    lv_obj_t* layoutBtns_[domain::kHomeLayoutCount] = {};
    const AppContext* ctx_ = nullptr;
};

} // namespace

App* settings_create() { return new (std::nothrow) SettingsApp; }
