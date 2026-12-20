#pragma once
/**
 * @file Preferences.h
 * @brief ESP32 Preferences(NVS) 的仿真替身：进程内键值存储。
 *
 * 仿真每次启动都视为一台全新设备，因此不落盘；同一进程内共享数据，
 * 用来验证设置服务的读写流程本身。真实持久化由固件端 NVS 负责。
 */
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

class Preferences {
public:
    bool begin(const char* name, bool readOnly = false, const char* partition = nullptr) {
        (void)readOnly;
        (void)partition;
        ns_ = name ? name : "";
        return true;
    }

    void end() { ns_.clear(); }
    bool clear() { return true; }

    size_t putBool(const char* key, bool value) { return put(key, value ? 1u : 0u); }

    size_t putUChar(const char* key, uint8_t value) { return put(key, (uint32_t)value); }

    bool getBool(const char* key, bool defaultValue = false) {
        const uint32_t* v = find(key);
        return v ? (*v != 0) : defaultValue;
    }

    uint8_t getUChar(const char* key, uint8_t defaultValue = 0) {
        const uint32_t* v = find(key);
        return v ? (uint8_t)*v : defaultValue;
    }

private:
    size_t put(const char* key, uint32_t value) {
        if (ns_.empty() || !key) return 0;
        store()[ns_][key] = value;
        return 1;
    }

    const uint32_t* find(const char* key) const {
        if (ns_.empty() || !key) return nullptr;
        auto ns = store().find(ns_);
        if (ns == store().end()) return nullptr;
        auto it = ns->second.find(key);
        return it == ns->second.end() ? nullptr : &it->second;
    }

    static std::map<std::string, std::map<std::string, uint32_t>>& store() {
        static std::map<std::string, std::map<std::string, uint32_t>> s;
        return s;
    }

    std::string ns_;
};
