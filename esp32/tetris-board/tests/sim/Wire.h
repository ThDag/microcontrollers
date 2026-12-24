#pragma once
#include <Arduino.h>
#include <vector>
struct TwoWire {
  void begin() {}
  void begin(int, int, uint32_t = 0) {}
  void setClock(uint32_t hz) { clock = hz; }
  void beginTransmission(uint8_t to) { address = to; out.clear(); }
  size_t write(uint8_t b) { out.push_back(b); return 1; }
  size_t write(const uint8_t *data, size_t n) { out.insert(out.end(), data, data + n); return n; }
  uint8_t endTransmission(bool stop = true);
  size_t requestFrom(uint8_t from, size_t n, bool stop);
  size_t readBytes(uint8_t *data, size_t n);
  uint32_t clock = 100000;
  uint8_t address = 0;
  std::vector<uint8_t> out, in;
};
extern TwoWire Wire;
