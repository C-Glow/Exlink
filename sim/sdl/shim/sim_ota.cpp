#include <cstring>
#include <string>
#include <vector>

#include "esp_ota_ops.h"
#include "sim_hw.h"

namespace {

struct SimOta {
    uint8_t  runningSlot = 0;
    uint8_t  bootSlot = 0;
    uint32_t bootSetCount = 0;
    uint32_t restartCount = 0;
    uint32_t validMarkCount = 0;
    uint32_t lastRestartBootSlot = 0;
    bool     active = false;
    bool     failBegin = false;
    bool     failWrite = false;
    bool     failEnd = false;
    bool     failSetBoot = false;
    uint8_t  updateSlot = 0;
    std::vector<uint8_t> image;

    esp_partition_t part[2] = {
        {ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, 0x20000, 0x700000, "ota_0"},
        {ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, 0x720000, 0x700000, "ota_1"},
    };
};

SimOta& s() {
    static SimOta inst;
    return inst;
}

} // namespace

const esp_partition_t* esp_ota_get_running_partition(void) {
    return &s().part[s().runningSlot & 1];
}

const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) {
    return &s().part[(s().runningSlot & 1) ^ 1];
}

esp_err_t esp_ota_begin(const esp_partition_t* update_partition, size_t image_size,
                        esp_ota_handle_t* out_handle) {
    SimOta& o = s();
    if (o.failBegin) return ESP_FAIL;
    if (!update_partition || update_partition == esp_ota_get_running_partition() || !out_handle) {
        return ESP_ERR_INVALID_ARG;
    }
    if (update_partition->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1 &&
        update_partition->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (image_size != OTA_SIZE_UNKNOWN && image_size != OTA_WITH_SEQUENTIAL_WRITES &&
        image_size > update_partition->size) {
        return ESP_ERR_INVALID_SIZE;
    }
    o.active = true;
    o.updateSlot = (uint8_t)(update_partition->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN);
    o.image.clear();
    *out_handle = 0x51A70001u;
    return ESP_OK;
}

esp_err_t esp_ota_write(esp_ota_handle_t handle, const void* data, size_t size) {
    SimOta& o = s();
    if (!o.active || handle != 0x51A70001u) return ESP_ERR_INVALID_ARG;
    if (o.failWrite || !data || size == 0) return ESP_FAIL;
    const esp_partition_t& p = o.part[o.updateSlot & 1];
    if (o.image.size() + size > p.size) return ESP_ERR_INVALID_SIZE;
    const uint8_t* bytes = (const uint8_t*)data;
    o.image.insert(o.image.end(), bytes, bytes + size);
    return ESP_OK;
}

esp_err_t esp_ota_end(esp_ota_handle_t handle) {
    SimOta& o = s();
    if (!o.active || handle != 0x51A70001u) return ESP_ERR_INVALID_ARG;
    o.active = false;
    if (o.failEnd) return ESP_ERR_OTA_VALIDATE_FAILED;
    if (o.image.empty() || o.image[0] != 0xE9) return ESP_ERR_OTA_VALIDATE_FAILED;
    return ESP_OK;
}

esp_err_t esp_ota_abort(esp_ota_handle_t handle) {
    SimOta& o = s();
    if (!o.active || handle != 0x51A70001u) return ESP_ERR_INVALID_ARG;
    o.active = false;
    o.image.clear();
    return ESP_OK;
}

esp_err_t esp_ota_set_boot_partition(const esp_partition_t* partition) {
    SimOta& o = s();
    if (o.failSetBoot) return ESP_FAIL;
    if (!partition) return ESP_ERR_INVALID_ARG;
    const uint8_t slot = (uint8_t)(partition->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN);
    if (partition->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 &&
        partition->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1) {
        return ESP_ERR_INVALID_ARG;
    }
    o.bootSlot = slot & 1;
    o.bootSetCount++;
    return ESP_OK;
}

esp_err_t esp_ota_get_partition_description(const esp_partition_t* partition,
                                             esp_app_desc_t* app_desc) {
    if (!partition || !app_desc) return ESP_ERR_INVALID_ARG;
    std::memset(app_desc, 0, sizeof(*app_desc));
    std::strncpy(app_desc->version, "0.1.0-sim", sizeof(app_desc->version) - 1);
    std::strncpy(app_desc->project_name, "Exlink", sizeof(app_desc->project_name) - 1);
    // 模拟镜像描述符校验：只认可合法的 esp_app_desc 结构，避免任意位置出现子串就通过。
    if (partition->subtype == (ESP_PARTITION_SUBTYPE_APP_OTA_MIN + s().updateSlot) &&
        s().image.size() >= 32 + sizeof(esp_app_desc_t)) {
        esp_app_desc_t desc;
        std::memcpy(&desc, s().image.data() + 32, sizeof(desc));
        if (desc.magic_word == 0xABCD5432u) {
            std::memcpy(app_desc, &desc, sizeof(*app_desc));
        } else {
            app_desc->magic_word = 0;
            std::strncpy(app_desc->project_name, "Other", sizeof(app_desc->project_name) - 1);
        }
    }
    return ESP_OK;
}

esp_err_t esp_ota_mark_app_valid_cancel_rollback(void) {
    s().validMarkCount++;
    return ESP_OK;
}

void esp_restart(void) {
    SimOta& o = s();
    o.restartCount++;
    o.lastRestartBootSlot = o.bootSlot;
    sim::log_line("[sim_ota] restart requested, boot_slot=%u", (unsigned)o.bootSlot);
}

namespace sim_ota {

void reset() {
    SimOta& o = s();
    o.runningSlot = 0;
    o.bootSlot = 0;
    o.bootSetCount = 0;
    o.restartCount = 0;
    o.validMarkCount = 0;
    o.lastRestartBootSlot = 0;
    o.active = false;
    o.failBegin = false;
    o.failWrite = false;
    o.failEnd = false;
    o.failSetBoot = false;
    o.updateSlot = 0;
    o.image.clear();
}
void set_running_slot(uint8_t slot) { s().runningSlot = slot & 1; }
uint8_t running_slot() { return s().runningSlot; }
uint8_t boot_slot() { return s().bootSlot; }
uint32_t boot_set_count() { return s().bootSetCount; }
uint32_t restart_count() { return s().restartCount; }
uint32_t valid_mark_count() { return s().validMarkCount; }
uint32_t last_restart_boot_slot() { return s().lastRestartBootSlot; }
uint32_t image_size() { return (uint32_t)s().image.size(); }
void set_fail_begin(bool fail) { s().failBegin = fail; }
void set_fail_write(bool fail) { s().failWrite = fail; }
void set_fail_end(bool fail) { s().failEnd = fail; }
void set_fail_set_boot(bool fail) { s().failSetBoot = fail; }

} // namespace sim_ota
