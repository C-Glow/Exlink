#include "catalog.h"

#include <strings.h>   // strcasecmp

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
#include "assets/icons.h"  // 图片资源声明（images.c 定义）

// 主表顺序 = 旧 app_registry::apps[] 顺序（home / pinmap / power / pwm / i2c /
// uart / dso / freq / wireless），sim 的数字键 1..8 就落在这张表的下标 1..8 上，
// 顺序不能动。它与主菜单顺序不同（菜单里 UART 在 I2C 之前），菜单顺序由下面的
// menu_slot 决定，两套顺序互不干涉。
const AppEntry kAppCatalog[] = {
    {AppId::Home,     &home_app,     "HOME",       nullptr,        nullptr,          -1},
    {AppId::PinMap,   &pinmap_app,   "Pin Map",    "Pin Map",      &pinmap_png,       0},
    {AppId::Power,    &power_app,    "DC POWER",   "DC POWER",     &power_png,        1},
    {AppId::Pwm,      &pwm_app,      "PWM OUT",    "PWM OUT",      &pwm_png,          2},
    {AppId::I2c,      &i2c_app,      "I2C SCAN",   "I2C SCAN",     &i2c_png,          4},
    {AppId::Uart,     &uart_app,     "UART",       "UART",         &usarthelper_png,  3},
    {AppId::Dso,      &dso_app,      "Simple DSO", "Simple DSO",   &DSO_png,          6},
    {AppId::Freq,     &freq_app,     "FRE Count",  "FRE Count",    &FREcounter_png,   8},
    {AppId::Wireless, &wireless_app, "BLE UART",   "BLE UART",     &wireless_png,     7},
    {AppId::Game2048, &game2048_app, "2048",       "2048",         &game2048_png,    10},
};
const int kAppCatalogCount = (int)(sizeof(kAppCatalog) / sizeof(kAppCatalog[0]));

static_assert(sizeof(kAppCatalog) / sizeof(kAppCatalog[0]) == (size_t)AppId::COUNT,
              "kAppCatalog 长度必须等于 AppId::COUNT（每加一个 AppId 必须加一条表项）");

namespace {

// 同一 App 的第二个菜单入口（旧 kTargets 里 Voltmeter→power_app、Device→pinmap_app）。
struct MenuAlias {
    const char* label;
    const void* icon;
    AppId       target;
    int8_t      slot;
};

const MenuAlias kAliases[] = {
    {"Voltmeter", &voltmeter_png, AppId::Power,  5},
    {"Device",    &readme_png,    AppId::PinMap, 9},
};

constexpr int kMenuMax = (int)(sizeof(kAppCatalog) / sizeof(kAppCatalog[0])) +
                         (int)(sizeof(kAliases) / sizeof(kAliases[0]));

// 合并视图：主表项（menu_slot >= 0）+ 别名，按 slot 升序。
// 首次调用时构建一次；之后只读。只在 C1 主任务里调用，不需要加锁。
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
    // 插入排序：只有 10 个元素，比 <algorithm> 的 std::sort 省 Flash。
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
