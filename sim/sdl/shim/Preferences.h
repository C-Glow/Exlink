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
#include <cstring>
#include <map>
#include <string>
#include <vector>

class Preferences {
public:
    bool begin(const char* name, bool readOnly = false, const char* partition = nullptr) {
        (void)readOnly;
        (void)partition;
        ns_ = name ? name : "";
        return true;
    }

    void end() { ns_.clear(); }
    bool clear() {
        store().erase(ns_);
        bytes_store().erase(ns_);
        return true;
    }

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

    size_t putBytes(const char* key, const void* value, size_t len) {
        if (ns_.empty() || !key || !value) return 0;
        auto& s = bytes_store()[ns_][key];
        s.assign((const uint8_t*)value, (const uint8_t*)value + len);
        return len;
    }

    size_t getBytesLength(const char* key) {
        auto ns = bytes_store().find(ns_);
        if (ns == bytes_store().end()) return 0;
        auto it = ns->second.find(key ? key : "");
        return it == ns->second.end() ? 0 : it->second.size();
    }

    size_t getBytes(const char* key, void* buf, size_t maxLen) {
        auto ns = bytes_store().find(ns_);
        if (ns == bytes_store().end() || !buf) return 0;
        auto it = ns->second.find(key ? key : "");
        if (it == ns->second.end()) return 0;
        const size_t n = it->second.size() < maxLen ? it->second.size() : maxLen;
        std::memcpy(buf, it->second.data(), n);
        return n;
    }

    bool isKey(const char* key) const {
        if (ns_.empty() || !key) return false;
        auto ns = bytes_store().find(ns_);
        if (ns != bytes_store().end() && ns->second.count(key) != 0) return true;
        auto us = store().find(ns_);
        return us != store().end() && us->second.count(key) != 0;
    }

    bool remove(const char* key) {
        if (ns_.empty() || !key) return false;
        store()[ns_].erase(key);
        bytes_store()[ns_].erase(key);
        return true;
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

    static std::map<std::string, std::map<std::string, std::vector<uint8_t>>>& bytes_store() {
        static std::map<std::string, std::map<std::string, std::vector<uint8_t>>> s;
        return s;
    }

    std::string ns_;
};
