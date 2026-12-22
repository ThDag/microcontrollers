#pragma once

#include "MouseMotion.h"

namespace BoardGyro {
bool begin();
bool read(GyroRates &rates);
void stop();
}
