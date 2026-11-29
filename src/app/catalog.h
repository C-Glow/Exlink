#pragma once
#include <cstdint>

class App;   // 只用作工厂返回类型，不在这里 include app.h

/**
 * App 注册表（唯一真相源）。
 *
 * 现状的两个毛病都归到这里解决：
 *   1) app_registry.h 在头文件里定义 App* apps[]，被 main.cpp 和 sim_main.cpp
 *      同时 include —— 头文件里定义对象，ODR 层面是隐患（第二个 TU 会各拿一份副本）。
 *   2) 主菜单两张表：home_app.cpp 的 kMenu（10 项文字+图标）和 kTargets（10 个 App
 *      指针）必须手工对齐，static_assert 只校验长度、校验不了对应关系。
 *      改成"一条 App 记录带一个菜单槽位号"，两张表合一。
 *
 * 新增一个 App 的步骤：这里加一个 AppId → catalog.cpp 的 kAppCatalog 加一行。
 * 漏加表项时 kAppCatalog 长度对不上 AppId::COUNT，static_assert 直接编译失败。
 */
enum class AppId : uint8_t {
    Home = 0,
    PinMap,
    Power,
    Pwm,
    Uart,
    I2c,
    Dso,
    Freq,
    Wireless,
    Game2048,
    COUNT
};

struct AppEntry {
    AppId         id;
    App&        (*factory)();   // 返回该 App 的单例引用（各 App 用函数内 static 实现）
    const char*   name;         // 必须与 App::name() 逐字节一致（verify.sh 与 sim 的 --app 依赖）
    const char*   menu_label;   // 主菜单格子文字；nullptr = 不进菜单
    const void*   icon;         // const lv_img_dsc_t*；nullptr 时不画图标
    int8_t        menu_slot;    // 在主菜单里的位置（0 起），-1 = 不进菜单
};

extern const AppEntry kAppCatalog[];
extern const int      kAppCatalogCount;

/** 主菜单里的一格。别名（Voltmeter/Device）与主表项合并后得到的视图。 */
struct MenuEntry {
    const char* label;
    const void* icon;
    AppId       target;
    int8_t      slot;      // 用于排序，同时是 home_app 的入口下标
};

// 按 id / 按 name 查；找不到返回 nullptr。
const AppEntry* catalog_find(AppId id);
const AppEntry* catalog_find_by_name(const char* name);   // strcasecmp

// 主菜单全部格子，已按 slot 升序排好（顺序与旧 kMenu 逐项一致）。
const MenuEntry* catalog_menu_items(int* count_out);
