/**
 * @file test_settings.cpp
 * @brief 设置模型单测：默认值、脏数据钳位、档位到占空比映射与显示文案。
 */
#include "check.h"
#include "domain/settings_model.h"

void test_settings() {
    // 默认必须与改造前固定行为一致：提示音开、轻响（占空比 3）。
    CHECK(domain::kDefaultSettings.keyBeep);
    CHECK(domain::kDefaultSettings.beepVolume == (uint8_t)domain::BeepVolume::Low);
    CHECK(domain::kDefaultSettings.homeLayout == (uint8_t)domain::HomeLayout::Grid);
    CHECK(domain::beep_duty(domain::BeepVolume::Low) == 3);

    // 档位越高占空比越大，且都在 8 位范围内、不超过半占空（方波 50% 已是最大响度）。
    const uint8_t low = domain::beep_duty(domain::BeepVolume::Low);
    const uint8_t mid = domain::beep_duty(domain::BeepVolume::Mid);
    const uint8_t high = domain::beep_duty(domain::BeepVolume::High);
    CHECK(mid > low);
    CHECK(high > mid);
    CHECK(high <= 127);

    // 合法档位原样保留；越界脏数据一律回落 Low，不能意外放大音量。
    CHECK(domain::beep_volume_from_u8(0) == domain::BeepVolume::Low);
    CHECK(domain::beep_volume_from_u8(1) == domain::BeepVolume::Mid);
    CHECK(domain::beep_volume_from_u8(2) == domain::BeepVolume::High);
    CHECK(domain::beep_volume_from_u8(3) == domain::BeepVolume::Low);
    CHECK(domain::beep_volume_from_u8(255) == domain::BeepVolume::Low);

    // 文案为 ASCII 三段，顺序与枚举一致，供分段按钮直接使用。
    CHECK(domain::beep_volume_name(domain::BeepVolume::Low)[0] == 'L');
    CHECK(domain::beep_volume_name(domain::BeepVolume::Mid)[1] == 'I');
    CHECK(domain::beep_volume_name(domain::BeepVolume::High)[0] == 'H');
    CHECK(domain::kBeepVolumeCount == 3);

    // 桌面布局：默认网格，列表可选；越界脏数据回落网格。
    CHECK(domain::home_layout_from_u8(0) == domain::HomeLayout::Grid);
    CHECK(domain::home_layout_from_u8(1) == domain::HomeLayout::List);
    CHECK(domain::home_layout_from_u8(2) == domain::HomeLayout::Grid);
    CHECK(domain::home_layout_from_u8(255) == domain::HomeLayout::Grid);
    CHECK(domain::home_layout_name(domain::HomeLayout::Grid)[0] == 'G');
    CHECK(domain::home_layout_name(domain::HomeLayout::List)[0] == 'L');
    CHECK(domain::kHomeLayoutCount == 2);
}
