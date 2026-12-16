#pragma once
#include <cstdint>

namespace domain {

/**
 * @brief 固定间隔节流闸，@c due() 返回 true 时表示本次放行。
 *
 * 时间由调用方传入，host 单测可注入任意时间序列。
 */
class Every {
public:
    /** @brief 构造节流闸。@param interval_ms 放行间隔（ms）。 */
    explicit Every(uint32_t interval_ms) : interval_(interval_ms) {}

    /**
     * @brief 判断是否到达放行时刻，到达时更新上次放行时间。
     * @param now_ms 当前时间（ms）。
     * @return 距上次放行达到间隔时返回 true。
     */
    bool due(uint32_t now_ms) {
        if (now_ms - last_ < interval_) return false;
        last_ = now_ms;
        return true;
    }

    /** @brief 将上次放行时间重置为 @p now_ms。 */
    void reset(uint32_t now_ms) { last_ = now_ms; }
    /** @brief 返回放行间隔（ms）。 */
    uint32_t interval() const { return interval_; }

private:
    uint32_t interval_;
    uint32_t last_ = 0;
};

} // namespace domain
