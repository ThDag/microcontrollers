#pragma once

#include <math.h>
#include <stdint.h>

struct GyroRates {
  float x, y, z; // degrees per second
};

struct MouseDelta {
  int8_t x, y;
};

class MouseMotion {
public:
  static constexpr unsigned CalibrationSamples = 104;

  unsigned progress() const { return samples; }
  bool ready() const { return samples == CalibrationSamples; }

  // Require a continuous quiet window. A bump restarts the measurement.
  void calibrate(GyroRates rate) {
    if (ready())
      return;
    if (!stable(rate.x, bias.x) || !stable(rate.y, bias.y) ||
        !stable(rate.z, bias.z)) {
      samples = 0;
      return;
    }
    ++samples;
    bias.x += (rate.x - bias.x) / samples;
    bias.y += (rate.y - bias.y) / samples;
    bias.z += (rate.z - bias.z) / samples;
  }

  void pause() {
    horizontal = {};
    vertical = {};
  }

  MouseDelta move(GyroRates rate, uint32_t elapsedMs, float speed, uint8_t orientation) {
    if (!ready() || elapsedMs > 60) {
      pause();
      return {};
    }
    const float x = rate.x - bias.x, y = rate.y - bias.y;
    const float pitch[] = {-x, -y, x, y};
    return {horizontal.step(bias.z - rate.z, elapsedMs, speed),
            vertical.step(pitch[orientation % 4], elapsedMs, speed)};
  }

private:
  bool stable(float value, float mean) const {
    return fabsf(value) < 5.0f && (!samples || fabsf(value - mean) < 1.0f);
  }

  struct Axis {
    float filtered = 0;
    float remainder = 0;

    int8_t step(float rate, uint32_t ms, float speed) {
      // A 20 ms low-pass filter and soft dead zone suppress hand tremor.
      filtered += (rate - filtered) * ms / (20.0f + ms);
      const float magnitude = fabsf(filtered) - 1.2f;
      if (magnitude <= 0)
        return 0;
      // Fine aiming at low rates, faster travel on deliberate sweeps.
      const float gain = speed * (6.0f + fminf(12.0f, magnitude * 0.24f));
      const float counts = remainder + copysignf(magnitude * gain, filtered) * ms * 0.001f;
      const float whole = truncf(counts);
      remainder = counts - whole;
      return static_cast<int8_t>(fmaxf(-127, fminf(127, whole)));
    }
  };

  unsigned samples = 0;
  GyroRates bias = {};
  Axis horizontal, vertical;
};
