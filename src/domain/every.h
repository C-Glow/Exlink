#pragma once
#include <cstdint>

/**
 * 节流闸：`if (gate.due(now)) {...}` 取代散落的 `if (now - last >= N)`。
 *
 * 时钟由调用方传入而不是内部调 millis()，这样同一份逻辑在 host 单测里
 * 可以喂任意时间序列 —— 不然"每 3 秒重试一次"这种规则只能靠等。
 */
namespace domain {

class Every {
public:
    explicit Every(uint32_t interval_ms) : interval_(interval_ms) {}

    bool due(uint32_t now_ms) {
        if (now_ms - last_ < interval_) return false;
        last_ = now_ms;
        return true;
    }

    void reset(uint32_t now_ms) { last_ = now_ms; }
    uint32_t interval() const { return interval_; }

private:
    uint32_t interval_;
    uint32_t last_ = 0;
};

} // namespace domain
