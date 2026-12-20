#include "catalog.h"

#include <strings.h>

#include "apps/home/home_app.h"
#include "apps/pinmap/pinmap_app.h"
#include "apps/power/power_app.h"
#include "apps/pwm/pwm_app.h"
#include "apps/uart/uart_app.h"
#include "apps/i2c/i2c_app.h"
#include "apps/dso/dso_app.h"
#include "apps/freq/freq_app.h"
#include "apps/wireless/wireless_app.h"
#include "apps/game2048/game2048_app.h"
#include "apps/settings/settings_app.h"
#include "apps/ota/ota_app.h"
#include "assets/icons.h"

// 表的顺序是 sim 数字键映射的依据（下标 1..9），不能调整；
// 主菜单顺序由 menu_slot 决定，两套顺序互不干涉。
const AppEntry kAppCatalog[] = {
    {AppId::Home,     &home_create,     "HOME",       nullptr,        nullptr,          -1},
    {AppId::PinMap,   &pinmap_create,   "Pin Map",    "Pin Map",      &home_pinmap_png,       0},
    {AppId::Power,    &power_create,    "DC POWER",   "DC POWER",     &home_power_png,        1},
    {AppId::Pwm,      &pwm_create,      "PWM OUT",    "PWM OUT",      &home_pwm_png,          2},
    {AppId::I2c,      &i2c_create,      "I2C SCAN",   "I2C SCAN",     &home_i2c_png,          4},
    {AppId::Uart,     &uart_create,     "UART",       "UART",         &home_usarthelper_png,  3},
    {AppId::Dso,      &dso_create,      "Simple DSO", "Simple DSO",   &home_DSO_png,          6},
    {AppId::Freq,     &freq_create,     "FRE Count",  "FRE Count",    &home_FREcounter_png,   8},
    {AppId::Wireless, &wireless_create, "BLE UART",   "BLE UART",     &home_wireless_png,     7},
    {AppId::Game2048, &game2048_create, "2048",       "2048",         &home_game2048_png,    10},
    {AppId::Settings, &settings_create, "Settings",   "Settings",     &home_settings_icon_png, 11},
    {AppId::Ota,      &ota_create,      "OTA",        nullptr,        nullptr,          -1},
};
const int kAppCatalogCount = (int)(sizeof(kAppCatalog) / sizeof(kAppCatalog[0]));

static_assert(sizeof(kAppCatalog) / sizeof(kAppCatalog[0]) == (size_t)AppId::COUNT,
              "kAppCatalog 长度必须等于 AppId::COUNT（每加一个 AppId 必须加一条表项）");

namespace {

// 同一 App 的额外菜单入口。
struct MenuAlias {
    const char* label;
    const void* icon;
    AppId       target;
    int8_t      slot;
};

const MenuAlias kAliases[] = {
    {"Voltmeter", &home_voltmeter_png, AppId::Power,  5},
    {"Device",    &home_readme_png,    AppId::PinMap, 9},
};

constexpr int kMenuMax = (int)(sizeof(kAppCatalog) / sizeof(kAppCatalog[0])) +
                         (int)(sizeof(kAliases) / sizeof(kAliases[0]));

// 首次调用时构建一次，之后只读；仅主任务访问，无需加锁。
MenuEntry g_menu[kMenuMax];
int       g_menuCount = 0;
bool      g_menuBuilt = false;

void build_menu() {
    int n = 0;
    for (int i = 0; i < kAppCatalogCount; i++) {
        const AppEntry& e = kAppCatalog[i];
        if (e.menu_slot < 0) continue;
        g_menu[n].label  = e.menu_label;
        g_menu[n].icon   = e.icon;
        g_menu[n].target = e.id;
        g_menu[n].slot   = e.menu_slot;
        n++;
    }
    for (const MenuAlias& a : kAliases) {
        g_menu[n].label  = a.label;
        g_menu[n].icon   = a.icon;
        g_menu[n].target = a.target;
        g_menu[n].slot   = a.slot;
        n++;
    }
    // 元素很少，插入排序比 std::sort 更省 Flash。
    for (int i = 1; i < n; i++) {
        MenuEntry key = g_menu[i];
        int j = i - 1;
        while (j >= 0 && g_menu[j].slot > key.slot) {
            g_menu[j + 1] = g_menu[j];
            j--;
        }
        g_menu[j + 1] = key;
    }
    g_menuCount = n;
    g_menuBuilt = true;
}

} // namespace

const AppEntry* catalog_find(AppId id) {
    for (int i = 0; i < kAppCatalogCount; i++) {
        if (kAppCatalog[i].id == id) return &kAppCatalog[i];
    }
    return nullptr;
}

const AppEntry* catalog_find_by_name(const char* name) {
    if (!name || !*name) return nullptr;
    for (int i = 0; i < kAppCatalogCount; i++) {
        const char* n = kAppCatalog[i].name;
        if (n && strcasecmp(n, name) == 0) return &kAppCatalog[i];
    }
    return nullptr;
}

const MenuEntry* catalog_menu_items(int* count_out) {
    if (!g_menuBuilt) build_menu();
    if (count_out) *count_out = g_menuCount;
    return g_menu;
}
