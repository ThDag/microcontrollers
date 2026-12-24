#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
class __FlashStringHelper;
struct String : std::string {
  using std::string::string;
};
struct Print {
  virtual ~Print() {}
  virtual size_t write(uint8_t) = 0;
  size_t print(const char *s) { size_t n = 0; while (*s) n += write(uint8_t(*s++)); return n; }
  size_t print(const __FlashStringHelper *s) { return print(reinterpret_cast<const char *>(s)); }
  size_t print(char c) { return write(uint8_t(c)); }
  size_t print(long long v) { return print(std::to_string(v).c_str()); }
  size_t print(int v) { return print((long long)v); }
  size_t print(unsigned v) { return print((long long)v); }
  size_t print(unsigned long v) { return print((long long)v); }
  template <typename T> size_t println(T v) { return print(v) + print('\n'); }
};
