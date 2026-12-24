#pragma once

#include <atomic>
#include <math.h>
#include <stdint.h>

namespace MicAudio {
constexpr int SampleRate = 16000;
constexpr int FrameSamples = SampleRate / 25; // 40 ms, 1280 bytes per WebSocket message
constexpr int Columns = 64;

struct Frame {
  int16_t samples[FrameSamples];
};

// The ESP32 stores 16-bit mono samples in 32-bit words, later sample first.
// Played in that order, speech gains a harsh metallic copy of itself.
inline void restoreOrder(int16_t *samples, int count) {
  for (int i = 0; i + 1 < count; i += 2) {
    const int16_t later = samples[i];
    samples[i] = samples[i + 1];
    samples[i + 1] = later;
  }
}

// Removes the microphone's drifting offset and low rumble (below about 90 Hz).
class HighPass {
public:
  float step(float in) {
    if (!started) {
      started = true;
      previous = in;
    }
    out = 0.965f * (out + in - previous);
    previous = in;
    return out;
  }

private:
  bool started = false;
  float previous = 0, out = 0;
};

// Prepares captured audio for listening. Loud peaks are rounded off
// gradually, since cutting them flat sounds like crackling.
class Cleaner {
public:
  void process(Frame &frame, int gain) {
    for (int16_t &sample : frame.samples)
      sample = lroundf(limit(filter.step(sample) * gain));
  }

private:
  static float limit(float value) {
    constexpr float knee = 20000, room = 32767 - knee;
    const float size = fabsf(value);
    return size <= knee ? value
                        : copysignf(knee + room * tanhf((size - knee) / room), value);
  }
  HighPass filter;
};

// Tells a deliberate blow or shout from the background, which it keeps
// learning unless told that a loud sound is expected.
class LoudnessMeter {
public:
  static constexpr int Block = 320; // 20 ms

  void add(const int16_t *samples, int count, bool expecting) {
    for (int i = 0; i < count; ++i) {
      const float value = filter.step(samples[i]);
      energy += value * value;
      if (++filled < Block)
        continue;
      level = sqrtf(energy / Block);
      energy = 0;
      filled = 0;
      if (!expecting)
        background += (fminf(level, 500) - background) * 0.08f;
    }
  }
  bool loud() const { return level > fmaxf(350, background * 4); }

private:
  HighPass filter;
  float energy = 0, level = 0, background = 0;
  int filled = 0;
};

// Holds frames through a short Wi-Fi stall. One task pushes, another pops.
class FrameQueue {
public:
  static constexpr unsigned Slots = 12;

  bool push(const Frame &frame) {
    const unsigned at = head.load(), next = (at + 1) % Slots;
    if (next == tail.load())
      return false;
    frames[at] = frame;
    head = next;
    return true;
  }
  // The consumer's side:
  Frame *front() { return tail.load() == head.load() ? nullptr : &frames[tail.load()]; }
  void pop() { tail = (tail.load() + 1) % Slots; }
  void clear() { tail = head.load(); }

private:
  Frame frames[Slots];
  std::atomic<unsigned> head{0}, tail{0};
};

// Keep both extrema in each column so a narrow transient stays visible.
// Scaling is for drawing only, never applied to the audio.
struct Waveform {
  struct Column { int8_t low, high; } columns[Columns];

  void plot(const Frame &frame, int height) {
    static_assert(FrameSamples % Columns == 0, "Use whole samples per column");
    int peak = 512;
    for (int sample : frame.samples) {
      const int magnitude = sample < 0 ? -sample : sample;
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
      column.low = low * height / peak;
      column.high = high * height / peak;
    }
  }
};
}
