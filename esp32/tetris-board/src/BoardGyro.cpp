#include <initializer_list>
#include <Wire.h>
#include "BoardGyro.h"

namespace BoardGyro {
namespace {
// LSM6DSM, on the same I2C bus as the OLED.
constexpr uint8_t WhoAmI = 0x0F, Ctrl1XL = 0x10, Ctrl2G = 0x11, Ctrl3C = 0x12;
constexpr uint8_t Status = 0x1E, OutXLowG = 0x22;
uint8_t address = 0;

bool readRegisters(uint8_t reg, uint8_t *data, size_t length) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) || Wire.requestFrom(address, length, true) != length)
    return false;
  return Wire.readBytes(data, length) == length;
}

bool writeRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

int16_t raw(const uint8_t *bytes) {
  return static_cast<int16_t>(bytes[0] | (bytes[1] << 8));
}
}

bool begin(bool withAcceleration) {
  for (uint8_t candidate : {0x6A, 0x6B}) {
    address = candidate;
    uint8_t id;
    if (readRegisters(WhoAmI, &id, 1) && id == 0x6A)
      return writeRegister(Ctrl3C, 0x44) && // block updates, auto-increment
             writeRegister(Ctrl1XL, withAcceleration ? 0x40 : 0) && // 104 Hz, +/-2 g
             writeRegister(Ctrl2G, 0x44); // 104 Hz, +/-500 degrees/s
  }
  address = 0;
  return false;
}

bool read(GyroRates &rates, Acceleration *acceleration) {
  uint8_t status, data[12];
  const uint8_t required = acceleration ? 0x03 : 0x02;
  if (!address || !readRegisters(Status, &status, 1) ||
      (status & required) != required ||
      !readRegisters(OutXLowG, data, acceleration ? 12 : 6))
    return false;
  constexpr float dps = 0.0175f, g = 0.000061f;
  rates = toControllerFrame(GyroRates{
      raw(data) * dps, raw(data + 2) * dps, raw(data + 4) * dps});
  if (acceleration) {
    *acceleration = toControllerFrame(Acceleration{
        raw(data + 6) * g, raw(data + 8) * g, raw(data + 10) * g});
  }
  return true;
}

void stop() {
  if (address) {
    writeRegister(Ctrl1XL, 0);
    writeRegister(Ctrl2G, 0);
  }
  address = 0;
}
}
