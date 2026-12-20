#include "domain/ota_boot_guard.h"

namespace domain {
namespace ota {

bool ota_boot_record_valid(const OtaBootRecord& rec) {
    if (rec.magic != kBootRecordMagic || rec.version != kBootRecordVersion) return false;
    if (rec.phase != kBootPhaseTrial) return false;
    if (rec.candidateSlot > 1 || rec.fallbackSlot > 1) return false;
    if (rec.candidateSlot == rec.fallbackSlot) return false;
    return true;
}

BootGuardResult ota_boot_guard_evaluate(const OtaBootRecord& rec, uint8_t runningSlot,
                                        uint8_t maxTrialBoots) {
    BootGuardResult r;
    if (!ota_boot_record_valid(rec)) {
        r.action = BootGuardAction::kClearRecord;
        return r;
    }
    if (runningSlot != rec.candidateSlot) {
        // 旧槽正常启动，旧记录不再有意义。
        r.action = BootGuardAction::kClearRecord;
        r.record = rec;
        return r;
    }
    const uint8_t limit = maxTrialBoots ? maxTrialBoots : 1;
    const uint8_t next = rec.attempts == 255 ? 255 : (uint8_t)(rec.attempts + 1);
    if (next > limit) {
        r.action = BootGuardAction::kRollback;
        r.record = rec;
        return r;
    }
    r.action = BootGuardAction::kPersistTrial;
    r.record = rec;
    r.record.attempts = next;
    return r;
}

} // namespace ota
} // namespace domain
