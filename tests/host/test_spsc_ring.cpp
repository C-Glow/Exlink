/**
 * @file test_spsc_ring.cpp
 * @brief SPSC 环形缓冲单测。
 */
#include "check.h"
#include <cstring>

#include "domain/spsc_ring.h"

void test_spsc_ring() {
    uint8_t storage[8];
    domain::SpscRing ring(storage, sizeof(storage));
    uint8_t out[8];

    CHECK(ring.capacity() == 8);
    CHECK(ring.size() == 0);
    CHECK(ring.pop(out, sizeof(out)) == 0);   // 空读不返回垃圾

    uint8_t a[3] = {1, 2, 3};
    CHECK(ring.push(a, 3));
    CHECK(ring.size() == 3);
    CHECK(ring.pop(out, sizeof(out)) == 3);
    CHECK(std::memcmp(out, a, 3) == 0);

    // U08：写满后 push 整帧丢弃并返回 false；不做部分写入，半帧数据比丢帧更难排查。
    uint8_t full[8] = {9, 8, 7, 6, 5, 4, 3, 2};
    CHECK(ring.push(full, 8));
    CHECK(!ring.push(a, 3));
    CHECK(ring.size() == 8);

    // 跨绕回：取 5 再写 5，读出的顺序必须还是先进先出。
    CHECK(ring.pop(out, 5) == 5);
    uint8_t more[5] = {11, 12, 13, 14, 15};
    CHECK(ring.push(more, 5));
    CHECK(ring.pop(out, sizeof(out)) == 8);
    const uint8_t expect[8] = {4, 3, 2, 11, 12, 13, 14, 15};
    CHECK(std::memcmp(out, expect, 8) == 0);

    // clear 只丢数据不丢容量。
    uint8_t one = 1;
    CHECK(ring.push(&one, 1));
    ring.clear();
    CHECK(ring.size() == 0);
}
