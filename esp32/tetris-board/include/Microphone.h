#pragma once

#include <stdint.h>

// The board's built-in PDM microphone.
namespace Microphone {
bool begin();
// Copies what has been captured so far without waiting. `count` must be even.
// Returns the number of samples in time order, or -1 on error.
int read(int16_t *samples, int count);
void end();
}
