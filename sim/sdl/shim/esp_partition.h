#pragma once
#include <cstdint>

/** @brief 仿真用分区描述。 */
typedef struct {
    uint8_t  type;
    uint8_t  subtype;
    uint32_t address;
    uint32_t size;
    char     label[17];
} esp_partition_t;

enum {
    ESP_PARTITION_TYPE_APP = 0x00,
    ESP_PARTITION_SUBTYPE_APP_OTA_MIN = 0x10,
    ESP_PARTITION_SUBTYPE_APP_OTA_0 = 0x10,
    ESP_PARTITION_SUBTYPE_APP_OTA_1 = 0x11,
};
