/**
 * 2048 纯逻辑单测。
 *
 * 合并规则是这类游戏最容易写错的地方（重复合并、方向反了、无效移动也生成新块），
 * 这里用固定盘面逐格钉住；随机生成只断言"值合法、落在空格"，不依赖具体随机数。
 */
#include "check.h"

#include "domain/game2048.h"

using domain::Dir;
using domain::Game2048;

namespace {

void put_row(Game2048& g, int row, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    g.set_cell(row, 0, a);
    g.set_cell(row, 1, b);
    g.set_cell(row, 2, c);
    g.set_cell(row, 3, d);
}

int nonzero(const Game2048& g) {
    int n = 0;
    for (int r = 0; r < Game2048::kSize; ++r) {
        for (int c = 0; c < Game2048::kSize; ++c) {
            if (g.at(r, c)) ++n;
        }
    }
    return n;
}

} // namespace

void test_game2048() {
    // ---- 初始盘：两个合法块、分数为 0 ----
    {
        Game2048 g;
        g.reset(12345u);
        CHECK(nonzero(g) == 2);
        CHECK(g.score() == 0);
        CHECK(!g.over());
        for (int r = 0; r < Game2048::kSize; ++r) {
            for (int c = 0; c < Game2048::kSize; ++c) {
                const uint32_t v = g.at(r, c);
                CHECK(v == 0 || v == 2 || v == 4);
            }
        }
    }

    // ---- 同一 seed 必须复现同一盘面（真机上换 seed 才是新局） ----
    {
        Game2048 a, b;
        a.reset(777u);
        b.reset(777u);
        for (int r = 0; r < Game2048::kSize; ++r) {
            for (int c = 0; c < Game2048::kSize; ++c) CHECK(a.at(r, c) == b.at(r, c));
        }
    }

    // ---- 左移：两个 2 合成 4，得 4 分 ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        put_row(g, 0, 2, 2, 0, 0);
        const uint32_t gained = g.move(Dir::Left);
        CHECK(gained == 4);
        CHECK(g.at(0, 0) == 4);
        CHECK(g.at(0, 3) == 0 || g.at(0, 3) == 2 || g.at(0, 3) == 4);
        /* 有效移动后必须生成一块：原来 2 个块，合并成 1 个，再生成 1 个。 */
        CHECK(nonzero(g) == 2);
    }

    // ---- [2,2,2,2] 一次只合一对：[4,4,0,0]，得 8 分 ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        put_row(g, 0, 2, 2, 2, 2);
        g.move(Dir::Left);
        CHECK(g.at(0, 0) == 4);
        CHECK(g.at(0, 1) == 4);
        CHECK(g.at(0, 2) == 0 || g.at(0, 2) == 2 || g.at(0, 2) == 4);
        CHECK(g.score() == 8);
    }

    // ---- [2,2,4,0] 左移后不能再合：[4,4] ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        put_row(g, 0, 2, 2, 4, 0);
        g.move(Dir::Left);
        CHECK(g.at(0, 0) == 4);
        CHECK(g.at(0, 1) == 4);
        CHECK(g.score() == 4);
    }

    // ---- 右移：合并到最右端 ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        put_row(g, 2, 0, 0, 2, 2);
        CHECK(g.move(Dir::Right) == 4);
        CHECK(g.at(2, 3) == 4);
        CHECK(g.score() == 4);
    }

    // ---- 上移 / 下移：竖列合并 ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        g.set_cell(1, 2, 2);
        g.set_cell(2, 2, 2);
        CHECK(g.move(Dir::Up) == 4);
        CHECK(g.at(0, 2) == 4);
        CHECK(g.score() == 4);
    }
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        g.set_cell(0, 1, 4);
        g.set_cell(1, 1, 4);
        CHECK(g.move(Dir::Down) == 8);
        CHECK(g.at(3, 1) == 8);
        CHECK(g.score() == 8);
    }

    // ---- 无效移动：不生成新块、不加分、盘面不变 ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        g.set_cell(0, 0, 2);
        CHECK(g.move(Dir::Left) == 0);
        CHECK(g.at(0, 0) == 2);
        CHECK(nonzero(g) == 1);
        CHECK(g.score() == 0);
    }

    // ---- 死局：满盘且没有相邻同值 ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        put_row(g, 0, 2, 4, 2, 4);
        put_row(g, 1, 4, 2, 4, 2);
        put_row(g, 2, 2, 4, 2, 4);
        put_row(g, 3, 4, 2, 4, 2);
        CHECK(!g.can_move());
        CHECK(g.move(Dir::Left) == 0);
        CHECK(!g.won());
    }

    // ---- 合成 2048 时置胜利位 ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        put_row(g, 0, 1024, 1024, 0, 0);
        CHECK(g.move(Dir::Left) == 2048);
        CHECK(g.won());
        CHECK(g.max_tile() == 2048);
    }

    // ---- 分数累加 ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        put_row(g, 0, 2, 2, 0, 0);
        put_row(g, 1, 4, 4, 0, 0);
        g.move(Dir::Left);
        CHECK(g.score() == 12);   // 4 + 8
    }

    // ---- 死局状态自愈：无效方向也要复查 can_move ----
    {
        Game2048 g;
        g.reset(1u);
        g.clear();
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                g.set_cell(r, c, ((r + c) & 1) ? 4u : 2u);
        CHECK(!g.over());                 // 摆盘不改状态
        CHECK(g.move(Dir::Left) == 0);    // 死局：每一行都动不了
        CHECK(g.over());
    }
}
