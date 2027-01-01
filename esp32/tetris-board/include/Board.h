#pragma once

#include <Arduino.h>

namespace Board {
// In ButtonId order: left top, left bottom, right top, right bottom.
constexpr uint8_t ButtonPins[] = {D6, D8, D1, D4};
constexpr uint8_t ButtonCount = sizeof(ButtonPins);

constexpr uint8_t Buzzer = D0; // passive, through a series resistor

constexpr uint8_t MicClock = MICC;
constexpr uint8_t MicData = MICD;

// The OLED and the motion sensor share this bus. Both support 400 kHz.
constexpr uint8_t OledSda = SDA;
constexpr uint8_t OledScl = SCL;
constexpr uint32_t BusHz = 400000;
constexpr uint8_t OledAddress = 0x3C;
constexpr int OledWidth = 128;
constexpr int OledHeight = 64;
constexpr uint8_t OledRotation = 3;
}
