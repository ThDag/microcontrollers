#pragma once

#include <stdint.h>

namespace MicAudio {
constexpr int SampleRate = 16000;
constexpr int FrameSamples = SampleRate / 25; // 40 ms, 1280 bytes per WebSocket message
constexpr int Columns = 64;

struct Frame {
  int16_t samples[FrameSamples];

  void amplify(int gain) {
    if (gain == 1)
      return;
    for (auto &sample : samples) {
      const int scaled = sample * gain;
      sample = scaled > 32767 ? 32767 : scaled < -32768 ? -32768 : scaled;
    }
  }
};

// Keep both extrema in each column so a narrow transient stays visible.
// Centering and scaling are for drawing only, never applied to the audio.
struct Waveform {
  struct Column { int8_t low, high; } columns[Columns];

  void plot(const Frame &frame, int height) {
    static_assert(FrameSamples % Columns == 0, "Use whole samples per column");
    int sum = 0;
    for (int sample : frame.samples)
      sum += sample;
    const int center = sum / FrameSamples;
    int peak = 512;
    for (int sample : frame.samples) {
      const int magnitude = sample > center ? sample - center : center - sample;
      if (magnitude > peak)
        peak = magnitude;
    }
    const int16_t *p = frame.samples;
    for (Column &column : columns) {
      int low = *p, high = *p;
      for (int j = 0; j < FrameSamples / Columns; ++j, ++p) {
        if (*p < low) low = *p;
        if (*p > high) high = *p;
      }
      column.low = (low - center) * height / peak;
      column.high = (high - center) * height / peak;
    }
  }
};
}
