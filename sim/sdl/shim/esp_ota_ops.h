#pragma once
#include <cstddef>
#include <cstdint>

#include "esp_app_desc.h"
#include "esp_err.h"
#include "esp_partition.h"

#define OTA_SIZE_UNKNOWN 0xFFFFFFFFu
#define OTA_WITH_SEQUENTIAL_WRITES 0xFFFFFFFEu

typedef uint32_t esp_ota_handle_t;

const esp_partition_t* esp_ota_get_running_partition(void);
const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t* start_from);
esp_err_t esp_ota_begin(const esp_partition_t* update_partition, size_t image_size,
                        esp_ota_handle_t* out_handle);
esp_err_t esp_ota_write(esp_ota_handle_t handle, const void* data, size_t size);
esp_err_t esp_ota_end(esp_ota_handle_t handle);
esp_err_t esp_ota_abort(esp_ota_handle_t handle);
esp_err_t esp_ota_set_boot_partition(const esp_partition_t* partition);
esp_err_t esp_ota_get_partition_description(const esp_partition_t* partition,
                                             esp_app_desc_t* app_desc);
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);

/** @brief 仿真 OTA 状态控制与观测（仅仿真器使用）。 */
namespace sim_ota {
void reset();
void set_running_slot(uint8_t slot);
uint8_t running_slot();
uint8_t boot_slot();
uint32_t boot_set_count();
uint32_t restart_count();
uint32_t valid_mark_count();
uint32_t last_restart_boot_slot();
uint32_t image_size();
void set_fail_begin(bool fail);
void set_fail_write(bool fail);
void set_fail_end(bool fail);
void set_fail_set_boot(bool fail);
} // namespace sim_ota
