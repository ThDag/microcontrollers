#pragma once

#include <stdint.h>

namespace Settings {
void load();
uint8_t contrast();
uint32_t sleepAfterMs(); // 0 means never
bool sound();
}
