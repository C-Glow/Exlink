#include "game2048.h"

namespace domain {

namespace {

/**
 * @brief 取第 @p line 行或列朝 @p dir 压缩后的格子下标。
 * @param dir 移动方向。
 * @param line 行或列下标。
 * @param idx 输出下标数组。
 *
 * idx[0] 是该方向上最靠前的格子 —— 移动、合并都按这个顺序处理，
 * 四个方向就共用一套压缩逻辑。
 */
void line_indices(Dir dir, int line, int idx[Game2048::kSize]) {
    for (int i = 0; i < Game2048::kSize; ++i) {
        int r = 0;
        int c = 0;
        switch (dir) {
        case Dir::Left:  r = line; c = i; break;
        case Dir::Right: r = line; c = Game2048::kSize - 1 - i; break;
        case Dir::Up:    r = i; c = line; break;
        case Dir::Down:  r = Game2048::kSize - 1 - i; c = line; break;
        }
        idx[i] = r * Game2048::kSize + c;
    }
}

} // namespace

void Game2048::reset(uint32_t seed) {
    for (uint32_t& v : cells_) v = 0;
    score_ = 0;
    won_   = false;
    over_  = false;
    // xorshift32 的状态不能为 0（否则永远输出 0），seed=0 时换成常量。
    rng_ = seed ? seed : 0x9E3779B9u;
    spawn();
    spawn();
    over_ = !can_move();
}

uint32_t Game2048::move(Dir dir) {
    uint32_t gained  = 0;
    bool     changed = false;

    for (int line = 0; line < kSize; ++line) {
        int idx[kSize];
        line_indices(dir, line, idx);

        // 先把非零值按方向压到前面，再依次合并相邻相等对，
        // 保证每个块一次移动中只合并一次。
        uint32_t packed[kSize] = {};
        int n = 0;
        for (int i = 0; i < kSize; ++i) {
            const uint32_t v = cells_[idx[i]];
            if (v) packed[n++] = v;
        }

        uint32_t out[kSize] = {};
        int m = 0;
        for (int i = 0; i < n; ++i) {
            if (i + 1 < n && packed[i] == packed[i + 1]) {
                const uint32_t merged = packed[i] * 2u;
                out[m++] = merged;
                gained += merged;
                if (merged >= kWinTile) won_ = true;
                ++i;
            } else {
                out[m++] = packed[i];
            }
        }

        for (int i = 0; i < kSize; ++i) {
            if (cells_[idx[i]] != out[i]) changed = true;
            cells_[idx[i]] = out[i];
        }
    }

    if (!changed) {
        // 盘面没动也要复查死局，外部直接摆盘后可能已经无路可走。
        if (!can_move()) over_ = true;
        return 0;
    }

    score_ += gained;
    spawn();
    if (!can_move()) over_ = true;
    return gained;
}

uint32_t Game2048::max_tile() const {
    uint32_t max = 0;
    for (uint32_t v : cells_) {
        if (v > max) max = v;
    }
    return max;
}

bool Game2048::can_move() const {
    for (uint32_t v : cells_) {
        if (!v) return true;
    }
    for (int r = 0; r < kSize; ++r) {
        for (int c = 0; c < kSize; ++c) {
            const uint32_t v = at(r, c);
            if (c + 1 < kSize && v == at(r, c + 1)) return true;
            if (r + 1 < kSize && v == at(r + 1, c)) return true;
        }
    }
    return false;
}

void Game2048::spawn() {
    int empty[kCells];
    int n = 0;
    for (int i = 0; i < kCells; ++i) {
        if (!cells_[i]) empty[n++] = i;
    }
    if (!n) return;

    // 标准 2048 比例：90% 生成 2，10% 生成 4。
    cells_[empty[rnd() % (uint32_t)n]] = (rnd() % 10u == 0u) ? 4u : 2u;
}

uint32_t Game2048::rnd() {
    uint32_t x = rng_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_ = x ? x : 0x9E3779B9u;
    return rng_;
}

} // namespace domain
