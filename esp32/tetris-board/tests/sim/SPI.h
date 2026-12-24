#pragma once
#include <Arduino.h>
struct SPISettings { SPISettings(int = 0, int = 0, int = 0) {} };
struct SPIClass {
  void begin() {}
  void beginTransaction(SPISettings) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t v) { return v; }
};
#define MSBFIRST 1
#define SPI_MODE0 0
extern SPIClass SPI;
