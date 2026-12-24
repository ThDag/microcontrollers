#pragma once
#include <cstdint>
#include <map>
#include <string>
extern std::map<std::string, uint32_t> flash;
struct Preferences {
  std::string prefix;
  bool begin(const char *name, bool = false) { prefix = std::string(name) + "/"; return true; }
  void end() {}
  uint32_t getUInt(const char *key, uint32_t fallback = 0) {
    auto it = flash.find(prefix + key);
    return it == flash.end() ? fallback : it->second;
  }
  void putUInt(const char *key, uint32_t value) { flash[prefix + key] = value; }
  uint8_t getUChar(const char *key, uint8_t fallback = 0) { return getUInt(key, fallback); }
  void putUChar(const char *key, uint8_t value) { putUInt(key, value); }
};
