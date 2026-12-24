#include "MicAudio.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace MicAudio;

static float tone(int n, float hz) { return sinf(6.2831853f * hz * n / SampleRate); }

int main() {
  static_assert(sizeof(Frame) == 1280 && SampleRate == 16000, "Check web player format");

  int16_t pairs[] = {2, 1, 4, 3, 6, 5};
  restoreOrder(pairs, 6);
  for (int i = 0; i < 6; ++i)
    assert(pairs[i] == i + 1);

  // A quiet voice on a large drifting offset comes out louder and centered,
  // with no step between frames.
  Cleaner cleaner;
  Frame audio;
  int n = 0, previous = 0, peak = 0, biggestStep = 0;
  for (int f = 0; f < 50; ++f) {
    for (int16_t &sample : audio.samples) {
      sample = -1500 + n / 40 + 100 * tone(n, 500);
      ++n;
    }
    cleaner.process(audio, 8);
    long sum = 0;
    for (int16_t sample : audio.samples) {
      sum += sample;
      if (f > 2) {
        const int step = abs(sample - previous);
        if (step > biggestStep) biggestStep = step;
        if (sample > peak) peak = sample;
      }
      previous = sample;
    }
    if (f > 2)
      assert(labs(sum / FrameSamples) < 20);
  }
  assert(peak > 700 && peak < 830 && biggestStep < 180);

  // Very loud sound is rounded off instead of wrapping or clipping flat.
  Cleaner loud;
  for (int i = 0; i < FrameSamples; ++i)
    audio.samples[i] = 6000 * tone(i, 1000);
  loud.process(audio, 32);
  int flat = 0;
  for (int i = 1; i < FrameSamples; ++i)
    flat += audio.samples[i] == audio.samples[i - 1] && abs(audio.samples[i]) < 32700;
  assert(!flat);
  for (int i = 32; i < FrameSamples; ++i)
    if (fabsf(tone(i, 1000)) > 0.9f)
      assert((audio.samples[i] > 0) == (tone(i, 1000) > 0));

  Waveform wave;
  memset(&audio, 0, sizeof(audio));
  wave.plot(audio, 17);
  for (auto col : wave.columns)
    assert(!col.low && !col.high);
  audio.samples[0] = -32768;
  audio.samples[FrameSamples - 1] = 32767;
  audio.samples[240] = 8192;
  audio.samples[249] = -8192;
  wave.plot(audio, 17);
  assert(wave.columns[0].low == -17 && wave.columns[Columns - 1].high >= 16);
  assert(wave.columns[24].high == 4 && wave.columns[24].low == -4);

  static FrameQueue queue;
  Frame frame = {};
  for (int round = 0; round < 5; ++round) {
    unsigned stored = 0;
    for (int i = 0; i < 20; ++i) {
      frame.samples[0] = i;
      stored += queue.push(frame);
    }
    assert(stored == FrameQueue::Slots - 1);
    for (unsigned i = 0; i < 5; ++i, queue.pop())
      assert(queue.front()->samples[0] == int(i));
    queue.clear();
    assert(!queue.front());
  }

  LoudnessMeter meter;
  int16_t block[320];
  auto hear = [&](int volume, int blocks, bool expecting) {
    int heard = 0;
    for (int b = 0; b < blocks; ++b) {
      for (int i = 0; i < 320; ++i)
        block[i] = -600 + volume * tone(i, 300);
      meter.add(block, 320, expecting);
      heard += meter.loud();
    }
    return heard;
  };
  assert(hear(20, 100, false) == 0);   // quiet room
  assert(hear(4000, 25, true) >= 24);  // blowing for half a second
  assert(hear(300, 200, false) <= 1);  // a noisy room is learned as normal
  assert(hear(300, 50, true) == 0);
  assert(hear(8000, 25, true) >= 24);  // and can still be blown over
  puts("Microphone order, cleanup, queue, waveform and loudness checks passed.");
}
