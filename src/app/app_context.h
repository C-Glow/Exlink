#pragma once
#include <cstdint>

/**
 * @brief App 可用的外部能力集合，启动时由外壳构造并注入。
 *
 * 只含函数指针与 void*，避免本头文件把框架和服务层拖进 App 的依赖图。
 */
struct AppContext {
    /** @brief 导航回调；self 原样回传给函数，调用方无需了解其具体类型。 */
    struct Nav {
        void (*push)(uint8_t app_id, void* self);
        void (*pop)(void* self);
        bool (*at_home)(void* self);
    } nav = {nullptr, nullptr, nullptr};

    void* self = nullptr;   ///< 传给 nav 回调的不透明句柄
};
