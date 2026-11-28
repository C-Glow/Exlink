#pragma once
#include <cstdint>

/**
 * App 能拿到的全部外部能力，启动时由外壳构造一份、AppManager 传给 onEnter。
 * 刻意只放函数指针 + void*：这个头不 include 任何服务头或调度器头，
 * 所以 apps/ 层 include 它不会把框架和 L2 服务拖进依赖图。
 */
struct AppContext {
    // 导航。self 原样回传给这三个函数，通常是 AppManager 自己的地址 ——
    // 用 void* 是为了不在这个头里暴露 AppManager。
    struct Nav {
        void (*push)(uint8_t app_id, void* self);
        void (*pop)(void* self);
        bool (*at_home)(void* self);
    } nav = {nullptr, nullptr, nullptr};

    void* self = nullptr;
};
