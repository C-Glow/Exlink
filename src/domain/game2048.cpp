#include "game2048.h"

namespace domain {

namespace {

/**
 * 取一条线（第 line 行或第 line 列）在「朝 dir 方向压缩后」的格子下标。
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
    /* xorshift32 的状态不能是 0（会永远输出 0），seed=0 时换成常量。 */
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

        /* 先把非零值按方向压到前面，再只看相邻一对是否相等：
         * 这样 [2,2,2,2] 得到 [4,4]，而 [4,2,2] 得到 [4,4] —— 每个块一局只合一次。 */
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
                ++i;   // 跳过被吃掉的那一块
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
        /* 盘面没动，但依然要复查一次死局：否则一旦出现"已死却被判为可继续"的状态
         * （例如外部直接摆盘），玩家怎么滑都等不到 GAME OVER。 */
        if (!can_move()) over_ = true;
        return 0;             // 无效方向：不生成新块、不加分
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

    /* 标准 2048 的比例：90% 出 2，10% 出 4。 */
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
