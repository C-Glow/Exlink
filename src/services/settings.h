#pragma once
#include <cstdint>

#include "domain/settings_model.h"

/**
 * @file settings.h
 * @brief 设备全局设置服务：运行态唯一来源，负责 NVS 持久化并应用到蜂鸣器。
 *
 * 界面只读写本服务，不直接操作 NVS；HAL 只负责硬件，不保存用户偏好。
 */
namespace services {

class Settings {
public:
    /** @brief 从 NVS 载入（无存档用默认值）并应用到蜂鸣器，需在 buzzer::init 之后调用。 */
    void begin();

    /** @brief 当前设置快照（只读）。 */
    const domain::DeviceSettings& data() const { return data_; }
    /** @brief 按键提示音是否开启。 */
    bool key_beep() const { return data_.keyBeep; }
    /** @brief 当前音量档位（已钳位）。 */
    domain::BeepVolume beep_volume() const { return domain::beep_volume_from_u8(data_.beepVolume); }
    /** @brief 当前主菜单桌面布局（已钳位）。 */
    domain::HomeLayout home_layout() const { return domain::home_layout_from_u8(data_.homeLayout); }

    /** @brief 开关按键提示音：立即生效并保存；关闭时立即静音。 */
    void set_key_beep(bool on);
    /** @brief 设置音量档位：立即生效并保存；关闭提示音时仅保存，不发声。 */
    void set_beep_volume(domain::BeepVolume v);
    /** @brief 设置主菜单桌面布局并保存，下次进入主菜单时生效。 */
    void set_home_layout(domain::HomeLayout v);
    /** @brief 恢复默认设置，立即生效并保存。 */
    void reset_defaults();

private:
    void apply();
    void persist();

    domain::DeviceSettings data_{};
};

/** @brief 返回设置服务单例。 */
Settings& settings();

} // namespace services
