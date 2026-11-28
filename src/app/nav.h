#pragma once
#include "app/catalog.h"

/**
 * 导航接口：外壳与 App 之间唯一的界面切换通道。
 *
 * 为什么要有这个接口：现状 App 直接 `#include "../app_manager.h"` 再调
 * `AppManager::instance().push(...)`，于是每个 App 都认识调度器单例，
 * 调度器又认识所有 App —— 环形依赖，单独测一个 App 也拖不进整个框架。
 * 现在 App 只看到 AppContext::nav 里的三个函数指针（见 app_context.h），
 * `AppManager::instance` 只允许出现在组合根（shell/、main.cpp、app_manager.cpp）。
 */
class Navigator {
public:
    virtual ~Navigator() = default;

    /** 重置栈并进入 home。 */
    virtual void start(AppId home) = 0;
    /** 压栈并进入；查不到该 id 或栈满时静默忽略。 */
    virtual void push(AppId id) = 0;
    /** 弹栈回到上一个；栈底不弹。 */
    virtual void pop() = 0;
    virtual bool at_home() const = 0;
    virtual int  depth() const = 0;
    /** 当前 App 的 name()，空栈返回 "-"。给 sim 的 dump 用。 */
    virtual const char* current_name() const = 0;
};
