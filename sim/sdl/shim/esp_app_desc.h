#pragma once
#include <cstdint>

/** @brief 仿真用应用描述符，字段与 ESP-IDF esp_app_desc_t 常用字段对齐。 */
typedef struct {
    uint32_t magic_word;
    uint32_t secure_version;
    uint32_t reserv1[2];
    char     version[32];
    char     project_name[32];
    char     time[16];
    char     date[16];
    char     idf_ver[32];
} esp_app_desc_t;
