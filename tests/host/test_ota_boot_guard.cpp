#include "domain/ota_boot_guard.h"

#include "check.h"
using namespace domain::ota;

static OtaBootRecord valid_record() {
    OtaBootRecord r{};
    r.magic = kBootRecordMagic;
    r.version = kBootRecordVersion;
    r.phase = kBootPhaseTrial;
    r.candidateSlot = 1;
    r.fallbackSlot = 0;
    r.attempts = 0;
    return r;
}

void test_ota_boot_guard_validity() {
    CHECK(ota_boot_record_valid(valid_record()));
    OtaBootRecord r = valid_record();
    r.magic = 0;
    CHECK(!ota_boot_record_valid(r));
    r = valid_record();
    r.version = 2;
    CHECK(!ota_boot_record_valid(r));
    r = valid_record();
    r.phase = 2;
    CHECK(!ota_boot_record_valid(r));
    r = valid_record();
    r.fallbackSlot = 1;
    CHECK(!ota_boot_record_valid(r));
    r = valid_record();
    r.candidateSlot = 2;
    CHECK(!ota_boot_record_valid(r));
}

void test_ota_boot_guard_evaluate() {
    // 候选槽第 1~3 次启动：递增持久化；第 4 次回滚。
    OtaBootRecord r = valid_record();
    BootGuardResult res = ota_boot_guard_evaluate(r, 1);
    CHECK(res.action == BootGuardAction::kPersistTrial && res.record.attempts == 1);
    r.attempts = 2;
    res = ota_boot_guard_evaluate(r, 1);
    CHECK(res.action == BootGuardAction::kPersistTrial && res.record.attempts == 3);
    r.attempts = 3;
    res = ota_boot_guard_evaluate(r, 1);
    CHECK(res.action == BootGuardAction::kRollback);
    CHECK(res.record.fallbackSlot == 0 && res.record.candidateSlot == 1);

    // 旧槽正常启动：清记录。
    r = valid_record();
    res = ota_boot_guard_evaluate(r, 0);
    CHECK(res.action == BootGuardAction::kClearRecord);

    // 反向候选槽（旧槽 1 → 新槽 0）同样生效。
    r = valid_record();
    r.candidateSlot = 0;
    r.fallbackSlot = 1;
    r.attempts = 3;
    res = ota_boot_guard_evaluate(r, 0);
    CHECK(res.action == BootGuardAction::kRollback);
    CHECK(res.record.fallbackSlot == 1);

    // 无效记录按清理处理。
    r.magic = 0;
    res = ota_boot_guard_evaluate(r, 1);
    CHECK(res.action == BootGuardAction::kClearRecord);

    // 上限参数为 0 时按 1 处理；attempts 饱和不回绕。
    r = valid_record();
    res = ota_boot_guard_evaluate(r, 1, 0);
    CHECK(res.action == BootGuardAction::kPersistTrial && res.record.attempts == 1);
    res = ota_boot_guard_evaluate(res.record, 1, 0);
    CHECK(res.action == BootGuardAction::kRollback);
    r.attempts = 255;
    res = ota_boot_guard_evaluate(r, 1);
    CHECK(res.action == BootGuardAction::kRollback);
}

void test_ota_boot_guard() {
    test_ota_boot_guard_validity();
    test_ota_boot_guard_evaluate();
}
