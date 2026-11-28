#include "check.h"

#include "domain/every.h"

void test_every() {
    domain::Every gate(100);

    // 基准初值是 0，所以开机后不足一个间隔时不会立刻到期：
    // 服务层都在 begin() 里做首轮动作，闸门只管"后台重试节奏"。
    CHECK(!gate.due(0));
    CHECK(!gate.due(50));
    CHECK(!gate.due(99));
    CHECK(gate.due(100));
    CHECK(gate.due(200));

    // reset 把基准挪到 now，用来实现"重试前先等 500ms"这类逻辑。
    gate.reset(1000);
    CHECK(!gate.due(1050));
    CHECK(gate.due(1100));

    // 时间回绕：uint32 差值仍然成立，不会卡死。
    domain::Every wrap(10);
    CHECK(wrap.due(0xFFFFFFF0));
    CHECK(wrap.due(0x00000005));

    CHECK(gate.interval() == 100);
}
