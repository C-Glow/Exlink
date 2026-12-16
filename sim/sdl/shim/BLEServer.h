#pragma once
/**
 * @file BLEServer.h
 * @brief 转发到 BLEDevice.h 的兼容头。
 *
 * 实现集中在 BLEDevice.h，按 Arduino-ESP32 的头文件布局拆分，
 * 使固件的 #include <BLEServer.h> 等原样可用。
 */
#include "BLEDevice.h"
