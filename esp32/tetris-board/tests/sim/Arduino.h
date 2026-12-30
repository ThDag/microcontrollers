// Just enough of the Arduino core to run the real firmware on a computer.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using std::max;
using std::min;
typedef bool boolean;
typedef uint8_t byte;
#define PROGMEM
#define pgm_read_byte(p) (*(const uint8_t *)(p))
#define pgm_read_word(p) (*(const uint16_t *)(p))
#define pgm_read_dword(p) (*(const uint32_t *)(p))
#define pgm_read_pointer(p) (*(void *const *)(p))
class __FlashStringHelper;
#define F(s) reinterpret_cast<const __FlashStringHelper *>(s)
enum { LOW, HIGH, INPUT, OUTPUT, INPUT_PULLUP };
constexpr uint8_t D0 = 23, D1 = 22, D4 = 21, D6 = 18, D8 = 0, SDA = 4, SCL = 15, MICC = 13, MICD = 12;
#include "Print.h"
struct SerialPort : Print {
  size_t write(uint8_t) override { return 1; }
  void begin(int) {}
  void flush() {}
  void printf(const char *, ...) {}
};
extern SerialPort Serial;
uint32_t millis();
void delay(uint32_t ms);
inline void delayMicroseconds(int) {}
inline void yield() {}
inline float radians(float degrees) { return degrees * 0.017453293f; }
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
int digitalRead(int pin);
uint32_t ledcSetup(uint8_t channel, uint32_t hz, uint8_t bits);
void ledcAttachPin(uint8_t pin, uint8_t channel);
void ledcWrite(uint8_t channel, uint32_t duty);
uint32_t ledcWriteTone(uint8_t channel, uint32_t hz);
uint32_t esp_random();
bool btStarted();
inline bool setCpuFrequencyMhz(uint32_t) { return true; }
inline uint32_t getCpuFrequencyMhz() { return 160; }
