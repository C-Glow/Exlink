#include "services/settings.h"

#include <Preferences.h>

#include "hal/buzzer.h"
#include "hal/log.h"

namespace services {
namespace {

// NVS 键名上限 15 个字符。
constexpr const char* kNvsNamespace = "exlink";
constexpr const char* kKeyBeep = "key_beep";
constexpr const char* kKeyVolume = "beep_vol";
constexpr const char* kKeyLayout = "home_layout";

} // namespace

void Settings::begin() {
    data_ = domain::kDefaultSettings;

    Preferences prefs;
    if (prefs.begin(kNvsNamespace, false)) {
        data_.keyBeep = prefs.getBool(kKeyBeep, data_.keyBeep);
        data_.beepVolume = prefs.getUChar(kKeyVolume, data_.beepVolume);
        data_.homeLayout = prefs.getUChar(kKeyLayout, data_.homeLayout);
        prefs.end();
    } else {
        // NVS 打不开时仍让设置页可用，只是本次运行不持久化。
        hal::log::warn("SET", "nvs open failed, use defaults");
    }

    // 存档可能来自被改写或升级前的脏数据，统一钳位后再应用。
    data_.beepVolume = (uint8_t)domain::beep_volume_from_u8(data_.beepVolume);
    data_.homeLayout = (uint8_t)domain::home_layout_from_u8(data_.homeLayout);
    apply();
    hal::log::info("SET", "beep=%u vol=%u layout=%u", data_.keyBeep ? 1u : 0u,
                   (unsigned)data_.beepVolume, (unsigned)data_.homeLayout);
}

void Settings::set_key_beep(bool on) {
    if (data_.keyBeep == on) return;
    data_.keyBeep = on;
    apply();
    persist();
}

void Settings::set_beep_volume(domain::BeepVolume v) {
    const uint8_t level = (uint8_t)v;
    if (data_.beepVolume == level) return;
    data_.beepVolume = level;
    apply();
    persist();
}

void Settings::set_home_layout(domain::HomeLayout v) {
    const uint8_t layout = (uint8_t)v;
    if (data_.homeLayout == layout) return;
    data_.homeLayout = layout;
    persist();
}

void Settings::reset_defaults() {
    data_ = domain::kDefaultSettings;
    apply();
    persist();
}

void Settings::apply() {
    hal::buzzer::set_enabled(data_.keyBeep);
    hal::buzzer::set_duty(domain::beep_duty(beep_volume()));
}

void Settings::persist() {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, false)) {
        hal::log::warn("SET", "nvs open failed, not saved");
        return;
    }
    const size_t beep_ok = prefs.putBool(kKeyBeep, data_.keyBeep);
    const size_t vol_ok = prefs.putUChar(kKeyVolume, data_.beepVolume);
    const size_t layout_ok = prefs.putUChar(kKeyLayout, data_.homeLayout);
    prefs.end();
    if (beep_ok == 0 || vol_ok == 0 || layout_ok == 0) {
        hal::log::warn("SET", "nvs write failed");
    }
}

Settings& settings() {
    static Settings instance;
    return instance;
}

} // namespace services
