#pragma once
#include <cstdint>

namespace domain {

/** 2048 的四个移动方向。 */
enum class Dir : uint8_t { Left = 0, Right = 1, Up = 2, Down = 3 };

/**
 * 2048 棋盘（4x4 纯逻辑）。
 *
 * 格值直接存数字（2/4/8…，空格为 0），UI 只负责把它画出来。
 * 随机源是内置 xorshift32 而不是 rand()：host 单测可以用固定 seed
 * 复现同一盘面，真机上换一个 seed 就是新局。
 *
 * 不依赖 LVGL / Arduino —— 合并规则、计分、死局判定都能在 host 单测里逐格断言。
 */
class Game2048 {
public:
    static constexpr int kSize  = 4;
    static constexpr int kCells = kSize * kSize;
    static constexpr uint32_t kWinTile = 2048;

    /** 清空棋盘、分数归零，并按 seed 生成两个初始块。 */
    void reset(uint32_t seed);

    /**
     * 沿 dir 移动一次，返回本次得分增量；0 表示该方向无效（棋盘不变）。
     * 有效移动后自动在随机空格生成新块，并更新 won / over。
     */
    uint32_t move(Dir dir);

    uint32_t at(int row, int col) const { return cells_[row * kSize + col]; }
    uint32_t score() const { return score_; }
    bool     won() const { return won_; }
    bool     over() const { return over_; }
    uint32_t max_tile() const;

    /** 还有空格、或存在相邻同值 → 还能继续走。 */
    bool can_move() const;

    /** 测试 / 摆盘用：直接写格值，不做随机生成，也不改分数。 */
    void set_cell(int row, int col, uint32_t value) { cells_[row * kSize + col] = value; }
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
