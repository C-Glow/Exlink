#pragma once
#include "app/catalog.h"

/**
 * @brief 界面导航接口，外壳与 App 之间唯一的切换通道。
 *
 * App 只通过 AppContext::nav 中的函数指针间接导航，
 * AppManager 单例仅允许出现在组合根中。
 */
class Navigator {
public:
    virtual ~Navigator() = default;

    /** @brief 重置栈并进入 @p home。 */
    virtual void start(AppId home) = 0;
    /** @brief 压栈并进入 @p id；未注册或栈满时忽略。 */
    virtual void push(AppId id) = 0;
    /** @brief 弹栈回到上一层；栈底不弹。 */
    virtual void pop() = 0;
    /** @brief 当前是否位于栈底主菜单。 */
    virtual bool at_home() const = 0;
    /** @brief 当前栈深。 */
    virtual int  depth() const = 0;
    /** @brief 当前 App 的 name()；空栈返回 "-"。 */
    virtual const char* current_name() const = 0;
};
