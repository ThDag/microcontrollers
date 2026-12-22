#pragma once

#include <math.h>
#include <stdint.h>
#include "Motion.h"

struct Tilt {
  float x, y; // -1 to 1, positive right and down on the OLED
};

class TiltFilter {
public:
  bool ready() const { return stillMs >= 450 && samples >= 12; }

  void sample(GyroRates w, Acceleration a, uint32_t ms) {
    const float norm = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
    const bool steadyGravity = norm > 0.88f && norm < 1.12f;
    if (!ready()) {
      const bool moved = samples && (fabsf(a.x - center.x) > 0.12f ||
                                     fabsf(a.y - center.y) > 0.12f ||
                                     fabsf(a.z - center.z) > 0.12f);
      if (!steadyGravity || moved || ms > 100 ||
          fabsf(w.x) > 8 || fabsf(w.y) > 8 || fabsf(w.z) > 8) {
        *this = {};
        return;
      }
      ++samples;
      stillMs += ms;
      bias.x += (w.x - bias.x) / samples;
      bias.y += (w.y - bias.y) / samples;
      bias.z += (w.z - bias.z) / samples;
      center.x += (a.x - center.x) / samples;
      center.y += (a.y - center.y) / samples;
      center.z += (a.z - center.z) / samples;
      gravity = center;
      return;
    }

    // Rotate the gravity estimate opposite the board's rotation. The gyro
    // responds instantly, then the accelerometer corrects long-term drift.
    const float dt = fminf(ms, 50) * 0.001f;
    const float scale = 0.017453293f * dt;
    const float dx = (w.x - bias.x) * scale;
    const float dy = (w.y - bias.y) * scale;
    const float dz = (w.z - bias.z) * scale;
    const Acceleration g = gravity;
    gravity.x += g.y * dz - g.z * dy;
    gravity.y += g.z * dx - g.x * dz;
    gravity.z += g.x * dy - g.y * dx;
    // Keep repeated fast turns from growing the estimated vector.
    const float length = sqrtf(gravity.x * gravity.x + gravity.y * gravity.y +
                               gravity.z * gravity.z);
    gravity.x /= length;
    gravity.y /= length;
    gravity.z /= length;
    if (steadyGravity) {
      const float correction = dt / (0.16f + dt);
      gravity.x += (a.x - gravity.x) * correction;
      gravity.y += (a.y - gravity.y) * correction;
      gravity.z += (a.z - gravity.z) * correction;
    }
  }

  Tilt value(uint8_t turns) const {
    if (!ready())
      return {};
    float x = center.x - gravity.x;
    float y = (gravity.y - center.y) * (center.z < 0 ? -1 : 1);
    for (int i = 0; i < (turns & 3); ++i) {
      const float oldX = x;
      x = -y;
      y = oldX;
    }
    return {axis(x), axis(y)};
  }

private:
  static float axis(float component) {
    // Ignore about two degrees of tremor. Full travel at about 18 degrees.
    const float amount = (fabsf(component) - 0.035f) / 0.275f;
    return copysignf(fminf(1, fmaxf(0, amount)), component);
  }

  unsigned samples = 0, stillMs = 0;
  GyroRates bias = {};
  Acceleration center = {}, gravity = {};
};
