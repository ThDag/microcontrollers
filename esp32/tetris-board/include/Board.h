#pragma once

#include <Arduino.h>

namespace Board {
constexpr uint8_t LeftUp = D6;
constexpr uint8_t LeftDown = D8;
constexpr uint8_t RightUp = D1;
constexpr uint8_t RightDown = D4;
constexpr uint8_t MicClock = MICC;
constexpr uint8_t MicData = MICD;

constexpr uint8_t OledSda = SDA;
constexpr uint8_t OledScl = SCL;
constexpr uint8_t OledAddress = 0x3C;
constexpr int OledWidth = 128;
constexpr int OledHeight = 64;
constexpr uint8_t OledRotation = 3;
}
