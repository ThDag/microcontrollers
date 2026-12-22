#include "MicAudio.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace MicAudio;

int main() {
  static_assert(sizeof(Frame) == 1280 && SampleRate == 16000, "Check web player format");
  Frame audio = {};
  Waveform wave;
  for (int offset : {0, 2048, -32768, 32767}) {
    for (auto &sample : audio.samples)
      sample = offset;
    wave.plot(audio, 17);
    for (auto col : wave.columns)
      assert(!col.low && !col.high);
  }

  audio = {};
  audio.samples[0] = -32768;
  audio.samples[FrameSamples - 1] = 32767;
  audio.samples[240] = 8192;
  audio.samples[249] = -8192;
  const auto original = audio;
  audio.amplify(1);
  wave.plot(audio, 17);
  assert(!memcmp(&audio, &original, sizeof(audio)));
  assert(wave.columns[0].low == -17 && wave.columns[Columns - 1].high >= 16);
  assert(wave.columns[24].high == 4 && wave.columns[24].low == -4);
  for (auto col : wave.columns)
    assert(col.low >= -17 && col.high <= 17 && col.low <= col.high);

  audio.samples[10] = -250;
  audio.amplify(8);
  assert(audio.samples[10] == -2000);
  assert(audio.samples[0] == -32768 && audio.samples[FrameSamples - 1] == 32767);
  assert(audio.samples[240] == 32767 && audio.samples[249] == -32768);
  puts("Microphone gain, raw samples and waveform checks passed.");
}
