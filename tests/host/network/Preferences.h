#pragma once

#include <Arduino.h>
#include <cstring>
#include <map>
#include <variant>
#include <vector>

namespace nvs_test {
using Blob = std::vector<uint8_t>;
using Value = std::variant<std::string, uint16_t, uint8_t, Blob>;
inline std::map<std::string, Value> entries;
inline bool failBegin = false;
inline bool failWrite = false;
inline std::string failRead;
inline int writes = 0;
}

// One NVS namespace with the typed reads used by ConfigStore.
class Preferences {
public:
    bool begin(const char*, bool readOnly = false) {
        writable_ = !readOnly && !nvs_test::failBegin;
        return !nvs_test::failBegin;
    }
    void end() { writable_ = false; }
    bool clear() {
        if (!writable_ || nvs_test::failWrite) return false;
        nvs_test::entries.clear();
        return true;
    }
    bool isKey(const char* key) { return nvs_test::entries.count(key); }
    size_t putBytes(const char* key, const void* data, size_t size) {
        if (!writable_ || nvs_test::failWrite || !data || !size) return 0;
        const auto* bytes = static_cast<const uint8_t*>(data);
        nvs_test::entries[key] = nvs_test::Blob(bytes, bytes + size);
        ++nvs_test::writes;
        return size;
    }
    size_t getBytesLength(const char* key) {
        const auto* data = find<nvs_test::Blob>(key);
        return data ? data->size() : 0;
    }
    size_t getBytes(const char* key, void* out, size_t size) {
        const auto* data = find<nvs_test::Blob>(key);
        if (!data || data->size() > size || nvs_test::failRead == key) return 0;
        std::memcpy(out, data->data(), data->size());
        return data->size();
    }
    size_t getString(const char* key, char* out, size_t size) {
        const auto* text = find<std::string>(key);
        if (!text || text->size() >= size || nvs_test::failRead == key) return 0;
        std::memcpy(out, text->c_str(), text->size() + 1);
        return text->size() + 1;  // Includes the NUL even for an empty password.
    }
    uint16_t getUShort(const char* key, uint16_t fallback = 0) {
        const auto* value = find<uint16_t>(key);
        return value && nvs_test::failRead != key ? *value : fallback;
    }
    uint8_t getUChar(const char* key, uint8_t fallback = 0) {
        const auto* value = find<uint8_t>(key);
        return value && nvs_test::failRead != key ? *value : fallback;
    }

private:
    bool writable_ = false;
    template<typename T>
    const T* find(const char* key) {
        auto it = nvs_test::entries.find(key);
        return it == nvs_test::entries.end() ? nullptr : std::get_if<T>(&it->second);
    }
};
