#include "drivers/ota_flash.h"

#include <cstring>

#include <Preferences.h>
#include <esp_app_desc.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>

#include "hal/log.h"

namespace drivers {
namespace ota_flash {
namespace {

constexpr const char* kPrefsNs = "exlink_ota";
constexpr const char* kBootRecordKey = "boot_rec";

esp_ota_handle_t g_handle = 0;
uint32_t         g_total = 0;
uint32_t         g_written = 0;
Error            g_last_error = Error::kOk;
char             g_version[32] = {};

uint8_t slot_of(const esp_partition_t* p) {
    if (!p) return 0;
    if (p->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1) return 1;
    if (p->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0) return 0;
    return (uint8_t)(p->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN) & 1;
}

const esp_partition_t* part_for_slot(uint8_t slot) {
    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* inactive = esp_ota_get_next_update_partition(nullptr);
    if (!running || !inactive || inactive == running) return nullptr;
    if (slot == slot_of(running)) return running;
    if (slot == slot_of(inactive)) return inactive;
    return nullptr;
}

void set_error(Error e) { g_last_error = e; }

} // namespace

bool available() {
    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* inactive = esp_ota_get_next_update_partition(nullptr);
    return running && inactive && inactive != running && inactive->size > 0;
}

uint8_t running_slot() {
    return slot_of(esp_ota_get_running_partition());
}

uint8_t inactive_slot() {
    if (!available()) return 0;
    return slot_of(esp_ota_get_next_update_partition(nullptr));
}

uint32_t slot_capacity() {
    if (!available()) return 0;
    return esp_ota_get_next_update_partition(nullptr)->size;
}

bool begin(uint32_t total_size) {
    g_handle = 0;
    g_total = 0;
    g_written = 0;
    set_error(Error::kOk);
    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* inactive = esp_ota_get_next_update_partition(nullptr);
    if (!running || !inactive || inactive == running) {
        set_error(Error::kUnavailable);
        return false;
    }
    if (total_size == 0 || total_size > inactive->size) {
        set_error(Error::kBadSize);
        return false;
    }
    esp_ota_handle_t handle = 0;
    esp_err_t err = esp_ota_begin(inactive, OTA_WITH_SEQUENTIAL_WRITES, &handle);
    if (err != ESP_OK) {
        set_error(Error::kBegin);
        hal::log::error("OTA", "begin failed err=%d", (int)err);
        return false;
    }
    g_handle = handle;
    g_total = total_size;
    return true;
}

bool write(const uint8_t* data, uint32_t len) {
    if (!g_handle || !data || len == 0) {
        set_error(Error::kWrite);
        return false;
    }
    if (len > g_total - g_written) {
        set_error(Error::kBadSize);
        return false;
    }
    esp_err_t err = esp_ota_write(g_handle, data, (size_t)len);
    if (err != ESP_OK) {
        set_error(Error::kWrite);
        hal::log::error("OTA", "write failed err=%d", (int)err);
        return false;
    }
    g_written += len;
    return true;
}

bool finish(domain::ota::ImageInfo* info) {
    if (!g_handle) {
        set_error(Error::kFinish);
        return false;
    }
    const esp_ota_handle_t handle = g_handle;
    g_handle = 0;
    esp_err_t err = esp_ota_end(handle);
    if (err != ESP_OK) {
        set_error(Error::kFinish);
        hal::log::error("OTA", "end failed err=%d", (int)err);
        return false;
    }
    esp_app_desc_t run_desc = {};
    esp_app_desc_t new_desc = {};
    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* inactive = esp_ota_get_next_update_partition(nullptr);
    if (!running || !inactive ||
        esp_ota_get_partition_description(running, &run_desc) != ESP_OK ||
        esp_ota_get_partition_description(inactive, &new_desc) != ESP_OK ||
        std::strncmp(run_desc.project_name, new_desc.project_name,
                     sizeof(run_desc.project_name)) != 0) {
        set_error(Error::kVerify);
        hal::log::error("OTA", "image project mismatch");
        return false;
    }
    g_version[0] = '\0';
    if (info) {
        info->totalSize = g_written;
        info->runningSlot = slot_of(running);
        info->maxChunk = domain::ota::kMaxChunk;
        info->windowBytes = domain::ota::kWindowBytes;
        info->maxImageSize = inactive->size;
    }
    set_error(Error::kOk);
    return true;
}

void abort() {
    if (g_handle) {
        esp_ota_abort(g_handle);
        g_handle = 0;
    }
}

Error last_error() { return g_last_error; }

bool set_boot_partition(uint8_t slot) {
    const esp_partition_t* p = part_for_slot(slot);
    if (!p) {
        set_error(Error::kSetBoot);
        return false;
    }
    esp_err_t err = esp_ota_set_boot_partition(p);
    if (err != ESP_OK) {
        set_error(Error::kSetBoot);
        hal::log::error("OTA", "set boot %u failed err=%d", (unsigned)slot, (int)err);
        return false;
    }
    return true;
}

void restart() {
    hal::log::info("OTA", "restart requested");
    esp_restart();
}

void mark_running_valid() {
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK) {
        hal::log::debug("OTA", "mark valid err=%d", (int)err);
    }
}

bool load_boot_record(domain::ota::OtaBootRecord* out) {
    if (!out) return false;
    Preferences prefs;
    if (!prefs.begin(kPrefsNs, true)) return false;
    bool ok = false;
    if (prefs.getBytesLength(kBootRecordKey) == sizeof(domain::ota::OtaBootRecord)) {
        ok = prefs.getBytes(kBootRecordKey, out, sizeof(*out)) == sizeof(*out);
    }
    prefs.end();
    return ok;
}

bool save_boot_record(const domain::ota::OtaBootRecord& rec) {
    Preferences prefs;
    if (!prefs.begin(kPrefsNs, false)) return false;
    const size_t n = prefs.putBytes(kBootRecordKey, &rec, sizeof(rec));
    prefs.end();
    return n == sizeof(rec);
}

bool clear_boot_record() {
    Preferences prefs;
    if (!prefs.begin(kPrefsNs, false)) return false;
    prefs.remove(kBootRecordKey);
    // remove() 的返回值无法区分"删除失败"与"键本就不存在"；以键是否仍存在为准。
    const bool removed = !prefs.isKey(kBootRecordKey);
    prefs.end();
    return removed;
}

const char* running_version() {
    if (g_version[0] == '\0') {
        esp_app_desc_t desc = {};
        const esp_partition_t* running = esp_ota_get_running_partition();
        if (!running || esp_ota_get_partition_description(running, &desc) != ESP_OK) return "";
        std::strncpy(g_version, desc.version, sizeof(g_version) - 1);
        g_version[sizeof(g_version) - 1] = '\0';
    }
    return g_version;
}

} // namespace ota_flash
} // namespace drivers
