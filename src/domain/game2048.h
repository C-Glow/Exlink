#pragma once
#include <cstdint>

namespace domain {

/** @brief 2048 的移动方向。 */
enum class Dir : uint8_t { Left = 0, Right = 1, Up = 2, Down = 3 };

/**
 * @brief 4x4 2048 棋盘纯逻辑。
 *
 * 格值直接存数字（2/4/8…，空格为 0），UI 只负责绘制。
 * 随机源为内置 xorshift32，固定 seed 可在 host 单测复现同一盘面。
 *
 * 不依赖 LVGL / Arduino，合并规则、计分与死局判定均可 host 单测。
 */
class Game2048 {
public:
    static constexpr int kSize  = 4;
    static constexpr int kCells = kSize * kSize;
    static constexpr uint32_t kWinTile = 2048;

    /** @brief 清空棋盘、分数归零，并按 @p seed 生成两个初始块。 */
    void reset(uint32_t seed);

    /**
     * @brief 沿 @p dir 移动一次。
     * @param dir 移动方向。
     * @return 本次得分增量；0 表示棋盘未变化（无效方向）。
     *
     * 有效移动后自动在随机空格生成新块，并更新 won / over。
     */
    uint32_t move(Dir dir);

    /** @brief 读取指定格值；空格为 0。 */
    uint32_t at(int row, int col) const { return cells_[row * kSize + col]; }
    /** @brief 当前得分。 */
    uint32_t score() const { return score_; }
    /** @brief 是否已出现 2048 块。 */
    bool     won() const { return won_; }
    /** @brief 是否已无可行移动。 */
    bool     over() const { return over_; }
    /** @brief 当前盘面最大格值。 */
    uint32_t max_tile() const;

    /** @brief 是否还有空格或相邻同值块，即仍可继续移动。 */
    bool can_move() const;

    /** @brief 直接写入格值，不做随机生成，也不改分数；供测试摆盘使用。 */
    void set_cell(int row, int col, uint32_t value) { cells_[row * kSize + col] = value; }
    /** @brief 清空全部格值，不改变分数与状态。 */
    void clear() { for (uint32_t& v : cells_) v = 0; }

private:
    void     spawn();
    uint32_t rnd();

    uint32_t cells_[kCells] = {};
    uint32_t score_ = 0;
    uint32_t rng_   = 0x9E3779B9u;
    bool     won_   = false;
    bool     over_  = false;
};

} // namespace domain
