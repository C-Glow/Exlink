#include "apps/ota/ota_app.h"

#include <cstdio>
#include <cstring>
#include <new>

#include "drivers/ota_flash.h"
#include "hal/input_events.h"
#include "services/ota.h"
#include "ui/ui.h"

namespace {

using ui::ButtonKind;
using domain::ota::Error;
using domain::ota::State;

constexpr int kCardX = 26;
constexpr int kCardW = 258;
constexpr int kCardY = 46;
constexpr int kCardH = 94;
constexpr int kHintY = 146;
constexpr int kBtnY = 198;
constexpr int kBtnW = 125;
constexpr int kBtnH = 32;
constexpr int kBtnGap = 8;

const char* error_name(Error e) {
    switch (e) {
        case Error::kOk: return "OK";
        case Error::kNotArmed: return "NOT ARMED";
        case Error::kBadState: return "BAD STATE";
        case Error::kBadFrame: return "BAD FRAME";
        case Error::kTooLarge: return "TOO LARGE";
        case Error::kFlashBegin: return "FLASH BEGIN";
        case Error::kFlashWrite: return "FLASH WRITE";
        case Error::kFlashFinish: return "FLASH FINISH";
        case Error::kOffset: return "OFFSET";
        case Error::kSizeMismatch: return "SIZE MISMATCH";
        case Error::kVerify: return "VERIFY";
        case Error::kSetBoot: return "SET BOOT";
        case Error::kNvs: return "NVS";
        case Error::kOverflow: return "OVERFLOW";
        case Error::kInternal: return "INTERNAL";
        case Error::kTimeout: return "TIMEOUT";
        default: return "UNKNOWN";
    }
}

class OtaApp : public App {
public:
    const char* name() const override { return "OTA"; }
    bool allow_back() const override { return services::ota().state() != State::kDone; }

    void onEnter() override {
        ui::apply_screen(lv_scr_act());
        build_header();
        build_card();
        build_hint();
        build_footer();
        timer_ = lv_timer_create(timer_cb, 100, this);
        refresh();
    }

    void onExit() override {
        if (timer_) {
            lv_timer_del(timer_);
            timer_ = nullptr;
        }
        // 离开页面即取消未完成的武装/上传；Done 状态由服务忽略。
        services::ota().cancel();
    }

    void onLoop(uint32_t) override {}

private:
    static void timer_cb(lv_timer_t* t) {
        OtaApp* self = static_cast<OtaApp*>(t->user_data);
        if (self) self->refresh();
    }

    static void back_cb(lv_event_t*) {
        (void)lv_event_send(lv_scr_act(), EXLINK_EVENT_BACK_LONGPRESS, nullptr);
    }

    static void action_cb(lv_event_t* e) {
        OtaApp* self = static_cast<OtaApp*>(lv_event_get_user_data(e));
        services::Ota& svc = services::ota();
        if (svc.state() == State::kIdle || svc.state() == State::kError) svc.arm();
        if (self) self->refresh();
    }

    static void cancel_cb(lv_event_t* e) {
        OtaApp* self = static_cast<OtaApp*>(lv_event_get_user_data(e));
        services::ota().cancel();
        if (self) self->refresh();
    }

    void build_header() {
        lv_obj_t* title = lv_label_create(lv_scr_act());
        lv_label_set_text(title, "OTA Upgrade");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(ui::color::kText), 0);
        lv_obj_set_pos(title, kCardX, 8);

        lv_obj_t* back = ui::make_button(lv_scr_act(), "BACK", &lv_font_montserrat_12, 68, 32,
                                         ButtonKind::kGhost);
        lv_obj_set_pos(back, kCardX + kCardW - 68, 10);
        lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, nullptr);
    }

    void build_card() {
        lv_obj_t* card = lv_obj_create(lv_scr_act());
        lv_obj_remove_style_all(card);
        lv_obj_set_size(card, kCardW, kCardH);
        lv_obj_set_pos(card, kCardX, kCardY);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(card, lv_color_hex(ui::color::kSurface), 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(ui::color::kBorder), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_radius(card, 12, 0);

        stateLbl_ = lv_label_create(card);
        lv_label_set_text(stateLbl_, "Idle");
        lv_obj_set_style_text_font(stateLbl_, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(stateLbl_, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_pos(stateLbl_, 14, 10);

        slotLbl_ = lv_label_create(card);
        lv_label_set_text(slotLbl_, "");
        lv_obj_set_style_text_font(slotLbl_, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(slotLbl_, lv_color_hex(ui::color::kTextMuted), 0);
        lv_obj_align(slotLbl_, LV_ALIGN_TOP_RIGHT, -14, 14);

        bar_ = lv_bar_create(card);
        lv_obj_set_size(bar_, kCardW - 28, 10);
        lv_obj_set_pos(bar_, 14, 50);
        lv_bar_set_range(bar_, 0, 1000);
        lv_bar_set_value(bar_, 0, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(bar_, lv_color_hex(ui::color::kSurfaceAlt), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bar_, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(bar_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(bar_, lv_color_hex(ui::color::kAccent), LV_PART_INDICATOR);
        lv_obj_set_style_radius(bar_, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);

        infoLbl_ = lv_label_create(card);
        lv_label_set_text(infoLbl_, "");
        lv_obj_set_style_text_font(infoLbl_, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(infoLbl_, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_pos(infoLbl_, 14, 70);
        lv_obj_set_width(infoLbl_, kCardW - 28);
        lv_label_set_long_mode(infoLbl_, LV_LABEL_LONG_DOT);
    }

    void build_hint() {
        hintLbl_ = lv_label_create(lv_scr_act());
        lv_obj_set_pos(hintLbl_, kCardX, kHintY);
        lv_obj_set_width(hintLbl_, kCardW);
        lv_label_set_long_mode(hintLbl_, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(hintLbl_, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(hintLbl_, lv_color_hex(ui::color::kTextDim), 0);
        lv_obj_set_style_text_line_space(hintLbl_, 2, 0);
        lv_label_set_text(hintLbl_, "");
    }

    void build_footer() {
        actionBtn_ = ui::make_button(lv_scr_act(), "Start Update", &lv_font_montserrat_12, kBtnW,
                                     kBtnH, ButtonKind::kPrimary);
        lv_obj_set_pos(actionBtn_, kCardX, kBtnY);
        lv_obj_add_event_cb(actionBtn_, action_cb, LV_EVENT_CLICKED, this);

        cancelBtn_ = ui::make_button(lv_scr_act(), "Cancel", &lv_font_montserrat_12, kBtnW, kBtnH,
                                     ButtonKind::kGhost);
        lv_obj_set_pos(cancelBtn_, kCardX + kBtnW + kBtnGap, kBtnY);
        lv_obj_add_event_cb(cancelBtn_, cancel_cb, LV_EVENT_CLICKED, this);
    }

    static void set_enabled(lv_obj_t* btn, bool enabled) {
        if (!btn) return;
        if (enabled) {
            lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        } else {
            lv_obj_clear_flag(btn, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_opa(btn, LV_OPA_50, 0);
        }
    }

    static void set_label(lv_obj_t* btn, const char* text) {
        lv_obj_t* lbl = btn ? lv_obj_get_child(btn, 0) : nullptr;
        if (lbl) lv_label_set_text(lbl, text);
    }

    void refresh() {
        services::Ota& svc = services::ota();
        const State st = svc.state();
        const Error err = svc.last_error();
        const uint32_t got = svc.received();
        const uint32_t total = svc.total();
        const uint8_t runSlot = drivers::ota_flash::running_slot();
        const uint8_t newSlot = drivers::ota_flash::inactive_slot();
        char buf[64];

        // 顶部槽位提示：A/B 标签与驱动槽号一致。
        std::snprintf(buf, sizeof(buf), "SLOT %c > %c", runSlot == 0 ? 'A' : 'B',
                      newSlot == 0 ? 'A' : 'B');
        if (std::strcmp(lv_label_get_text(slotLbl_), buf) != 0) lv_label_set_text(slotLbl_, buf);

        uint32_t permille = 0;
        uint32_t color = ui::color::kTextDim;
        const char* stateText = "Idle";
        const char* hint = "";
        bool canStart = false;
        bool canCancel = false;
        const char* actionText = "Start Update";

        if (svc.boot_action() == domain::ota::BootGuardAction::kRollback ||
            (svc.trial_active() && st == State::kIdle)) {
            stateText = "Verifying";
            color = ui::color::kAccent2;
            hint = "Confirming new firmware. OTA Upgrade unlocks after 10 s.";
            if (svc.boot_action() == domain::ota::BootGuardAction::kRollback) {
                stateText = "Rollback";
                color = ui::color::kWarning;
                hint = "Trial boot limit reached. Device is returning to the previous slot.";
            }
            std::snprintf(buf, sizeof(buf), "Previous firmware stays active");
            if (std::strcmp(lv_label_get_text(infoLbl_), buf) != 0) lv_label_set_text(infoLbl_, buf);
        } else {
            switch (st) {
                case State::kIdle:
                    stateText = "Idle";
                    color = ui::color::kTextDim;
                    hint = "Click Start Update, then open the PC updater page and connect within 2 minutes.";
                    canStart = true;
                    break;
                case State::kReady:
                    stateText = "Ready";
                    color = ui::color::kAccent;
                    hint = "Armed for 120 s. Open the PC updater page, connect to Exlink and start the upload.";
                    canCancel = true;
                    actionText = "Waiting...";
                    break;
                case State::kReceiving:
                    stateText = "Receiving";
                    color = ui::color::kAccent;
                    hint = "Keep the device connected and the PC page open until the upload finishes.";
                    canCancel = true;
                    actionText = "Uploading";
                    if (total > 0) {
                        permille = (uint32_t)(((uint64_t)got * 1000u) / total);
                        if (permille > 1000) permille = 1000;
                    }
                    break;
                case State::kDone:
                    stateText = "Update done";
                    color = ui::color::kSuccess;
                    hint = "Firmware verified and slot switched. Restarting in a moment.";
                    permille = 1000;
                    actionText = "Restarting";
                    break;
                case State::kError:
                    stateText = "Error";
                    color = ui::color::kDanger;
                    hint = "Cancel to clear, then select Retry to arm again. Current firmware stays intact.";
                    canStart = true;
                    canCancel = true;
                    actionText = "Retry";
                    break;
                default:
                    break;
            }
            if (st == State::kReceiving) {
                std::snprintf(buf, sizeof(buf), "%u / %u B  (%u%%)", (unsigned)got, (unsigned)total,
                              (unsigned)(permille / 10));
            } else if (st == State::kError) {
                std::snprintf(buf, sizeof(buf), "%s at %u B", error_name(err), (unsigned)got);
            } else if (st == State::kReady) {
                std::snprintf(buf, sizeof(buf), "Waiting for PC page to connect");
            } else if (st == State::kDone) {
                std::snprintf(buf, sizeof(buf), "%u B verified", (unsigned)got);
            } else {
                std::snprintf(buf, sizeof(buf), "Firmware %s", drivers::ota_flash::running_version());
                if (buf[9] == '\0') std::snprintf(buf, sizeof(buf), "No update in progress");
            }
            if (std::strcmp(lv_label_get_text(infoLbl_), buf) != 0) lv_label_set_text(infoLbl_, buf);
        }

        if (std::strcmp(lv_label_get_text(stateLbl_), stateText) != 0)
            lv_label_set_text(stateLbl_, stateText);
        lv_obj_set_style_text_color(stateLbl_, lv_color_hex(color), 0);
        lv_bar_set_value(bar_, (int32_t)permille, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(bar_, lv_color_hex(st == State::kError ? ui::color::kDanger
                                                                         : (st == State::kDone
                                                                                ? ui::color::kSuccess
                                                                                : ui::color::kAccent)),
                                  LV_PART_INDICATOR);
        lv_obj_set_style_text_color(
            infoLbl_, lv_color_hex(st == State::kError ? ui::color::kDanger : ui::color::kTextDim), 0);
        if (std::strcmp(lv_label_get_text(hintLbl_), hint) != 0) lv_label_set_text(hintLbl_, hint);

        set_label(actionBtn_, actionText);
        ui::set_button_kind(actionBtn_, canStart ? ButtonKind::kPrimary : ButtonKind::kGhost);
        if (!canStart) ui::set_button_text_color(actionBtn_, ui::color::kTextMuted);
        set_enabled(actionBtn_, canStart);
        ui::set_button_kind(cancelBtn_, ButtonKind::kGhost);
        if (!canCancel) ui::set_button_text_color(cancelBtn_, ui::color::kTextMuted);
        set_enabled(cancelBtn_, canCancel);
    }

    lv_timer_t* timer_ = nullptr;
    lv_obj_t* stateLbl_ = nullptr;
    lv_obj_t* slotLbl_ = nullptr;
    lv_obj_t* bar_ = nullptr;
    lv_obj_t* infoLbl_ = nullptr;
    lv_obj_t* hintLbl_ = nullptr;
    lv_obj_t* actionBtn_ = nullptr;
    lv_obj_t* cancelBtn_ = nullptr;
};

} // namespace

App* ota_create() {
    return new (std::nothrow) OtaApp();
}
