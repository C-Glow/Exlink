#pragma once
#include <cstdint>

/**
 * @file settings_model.h
 * @brief 设备全局设置的取值、默认值与蜂鸣器档位换算（纯逻辑，可 host 单测）。
 */
namespace domain {

/** @brief 按键提示音音量档位；枚举值即界面分段顺序。 */
enum class BeepVolume : uint8_t { Low = 0, Mid = 1, High = 2 };

/** @brief 合法音量档位数量。 */
constexpr uint8_t kBeepVolumeCount = 3;

/** @brief 主菜单桌面布局；枚举值即设置页分段顺序。 */
enum class HomeLayout : uint8_t { Grid = 0, List = 1 };

/** @brief 合法桌面布局数量。 */
constexpr uint8_t kHomeLayoutCount = 2;

/**
 * @brief 设备设置的完整快照。
 *
 * 默认值必须与改造前的固定行为一致：提示音开启、轻响、网格布局，
 * 这样首次上电（NVS 无存档）或恢复默认不会改变既有手感与界面。
 */
struct DeviceSettings {
    bool keyBeep = true;
    uint8_t beepVolume = (uint8_t)BeepVolume::Low;
    uint8_t homeLayout = (uint8_t)HomeLayout::Grid;
};

constexpr DeviceSettings kDefaultSettings{};

/** @brief 把存储值钳位到合法档位；脏数据回落 Low，避免意外变成最大音量。 */
inline BeepVolume beep_volume_from_u8(uint8_t v) {
    return v < kBeepVolumeCount ? (BeepVolume)v : BeepVolume::Low;
}

/** @brief 档位对应的 8 位 LEDC 占空比；Low 保持原机轻响值 3。 */
inline uint8_t beep_duty(BeepVolume v) {
    switch (v) {
    case BeepVolume::Mid: return 12;
    case BeepVolume::High: return 24;
    case BeepVolume::Low:
    default: return 3;
    }
}

/** @brief 档位显示文案（ASCII；Montserrat 字体不含中文字形）。 */
inline const char* beep_volume_name(BeepVolume v) {
    switch (v) {
    case BeepVolume::Mid: return "MID";
    case BeepVolume::High: return "HIGH";
    case BeepVolume::Low:
    default: return "LOW";
    }
}

/** @brief 把存储值钳位到合法布局；脏数据回落 Grid，避免出现无法渲染的桌面。 */
inline HomeLayout home_layout_from_u8(uint8_t v) {
    return v < kHomeLayoutCount ? (HomeLayout)v : HomeLayout::Grid;
}

/** @brief 布局显示文案（ASCII；Montserrat 字体不含中文字形）。 */
inline const char* home_layout_name(HomeLayout v) {
    switch (v) {
    case HomeLayout::List: return "LIST";
    case HomeLayout::Grid:
    default: return "GRID";
    }
}

} // namespace domain
