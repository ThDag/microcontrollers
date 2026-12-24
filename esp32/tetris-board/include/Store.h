#pragma once

#include <stdint.h>

// Small values that survive power loss. Keys are at most 15 characters.
namespace Store {
uint32_t get(const char *key, uint32_t fallback = 0);
void put(const char *key, uint32_t value);
}
