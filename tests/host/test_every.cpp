/**
 * @file test_every.cpp
 * @brief domain::Every 周期闸门单测。
 */
#include "check.h"

#include "domain/every.h"

void test_every() {
    domain::Every gate(100);

    // 基准初值为 0：不足一个间隔不会到期；服务层在 begin() 执行首轮动作，闸门只负责重试节奏。
    CHECK(!gate.due(0));
    CHECK(!gate.due(50));
    CHECK(!gate.due(99));
    CHECK(gate.due(100));
    CHECK(gate.due(200));

    // reset 将基准移到 now，用于“重试前等待固定时间”的场景。
    gate.reset(1000);
    CHECK(!gate.due(1050));
    CHECK(gate.due(1100));

    // 时间回绕：uint32 差值仍然成立，不会卡死。
    domain::Every wrap(10);
    CHECK(wrap.due(0xFFFFFFF0));
    CHECK(wrap.due(0x00000005));

    CHECK(gate.interval() == 100);
}
