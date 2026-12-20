#pragma once
/** @brief 仿真用 ESP-IDF 错误码替身。 */
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_SIZE 0x110
#define ESP_ERR_OTA_VALIDATE_FAILED 0x1503
