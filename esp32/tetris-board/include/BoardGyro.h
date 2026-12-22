#pragma once

#include "Motion.h"

namespace BoardGyro {
// Component side up, with the board's top pointing at the OLED's right edge.
// The board's +Y points right and +X points down. Preserve the upright
// coordinate system expected by the apps (+X right, +Y up, +Z out).
template <typename Vector>
constexpr Vector toControllerFrame(Vector board) {
  return {board.y, -board.x, board.z};
}

bool begin(bool withAcceleration = false);
// Both readings are returned in the controller frame, before calibration.
bool read(GyroRates &rates, Acceleration *acceleration = nullptr);
void stop();
}
