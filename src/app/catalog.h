#pragma once
#include <cstdint>

class App;

/**
 * @brief App 标识符，顺序与 kAppCatalog 一致。
 *
 * 新增 App 时在此添加枚举值，并在 catalog.cpp 的 kAppCatalog 中补一行；
 * 表长与 AppId::COUNT 由 static_assert 保证一致。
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
    Settings,
    Ota,
    COUNT
};

struct AppEntry {
    AppId         id;
    App*        (*create)();    ///< 返回新实例；每次进入都调用，失败返回 nullptr
    const char*   name;         ///< 必须与 App::name() 逐字节一致
    const char*   menu_label;   ///< 主菜单文字；nullptr 表示不进菜单
    const void*   icon;         ///< const lv_img_dsc_t*；nullptr 表示无图标
    int8_t        menu_slot;    ///< 主菜单槽位（0 起）；-1 表示不进菜单
};

extern const AppEntry kAppCatalog[];
extern const int      kAppCatalogCount;

/** @brief 主菜单的一项，由主表项与别名合并后生成。 */
struct MenuEntry {
    const char* label;
    const void* icon;
    AppId       target;
    int8_t      slot;      ///< 排序键，同时作为 home_app 的入口下标
};

/** @brief 按 id 查找 App 表项；@return 找不到返回 nullptr。 */
const AppEntry* catalog_find(AppId id);
/** @brief 按名称查找（忽略大小写）；@return 找不到返回 nullptr。 */
const AppEntry* catalog_find_by_name(const char* name);

/**
 * @brief 获取按 slot 升序排列的主菜单项。
 * @param count_out 非空时写入菜单项数量。
 * @return 内部静态数组，调用方不得修改。
 */
const MenuEntry* catalog_menu_items(int* count_out);
