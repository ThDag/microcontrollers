// Plays the synth without a board and listens to it.
// Pass a folder to save each vibe as a WAV file.
#include "../include/Synth.h"
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace Synth;

typedef std::vector<int16_t> Audio;
static Engine synth; // too big for a small stack

static float stepSeconds() { return 15.0f / vibes[synth.vibe].bpm; }

static Audio play(float seconds) {
  Audio audio(int(seconds * Rate));
  for (size_t at = 0; at < audio.size(); at += 48) // uneven to the blocks inside
    synth.render(&audio[at], std::min<size_t>(48, audio.size() - at));
  return audio;
}
static Audio playSteps(float steps) { return play(steps * stepSeconds()); }

static float loudness(const Audio &audio, float from = 0, float to = 1) {
  double sum = 0;
  const size_t a = audio.size() * from, b = audio.size() * to;
  for (size_t i = a; i < b; ++i)
    sum += double(audio[i]) * audio[i];
  return sqrt(sum / (b - a));
}
static void append(Audio &to, const Audio &more) { to.insert(to.end(), more.begin(), more.end()); }

static void save(const std::string &path, const Audio &audio) {
  FILE *f = fopen(path.c_str(), "wb");
  assert(f);
  const uint32_t bytes = audio.size() * 2, riff = 36 + bytes, sixteen = 16, rate = Rate,
                 perSecond = Rate * 2;
  const uint16_t one = 1, two = 2, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  fwrite(&sixteen, 4, 1, f); fwrite(&one, 2, 1, f); fwrite(&one, 2, 1, f);
  fwrite(&rate, 4, 1, f); fwrite(&perSecond, 4, 1, f); fwrite(&two, 2, 1, f);
  fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
  fwrite(audio.data(), 2, audio.size(), f);
  fclose(f);
}

// Someone having fun: groove, lead, loop, wobble, build and drop.
static Audio perform(int vibe) {
  synth.start(vibe);
  Audio all = playSteps(16);
  synth.record(true);
  synth.controls.lead = true;
  for (int i = 0; i < 32; ++i) {
    synth.controls.across = 0.7f * sinf(i * 0.4f);
    synth.controls.bright = 0.8f * sinf(i * 0.2f);
    append(all, playSteps(1));
  }
  synth.controls.lead = false;
  synth.record(false);
  append(all, playSteps(16));
  synth.controls.wub = true;
  for (int i = 0; i < 16; ++i) {
    synth.controls.across = i / 8.0f - 1;
    append(all, playSteps(1));
  }
  synth.controls.lead = true;
  append(all, playSteps(34));
  assert(synth.build == 1);
  synth.controls.lead = synth.controls.wub = false;
  append(all, playSteps(36));
  assert(synth.drops == 1);
  synth.fill();
  append(all, playSteps(24));
  return all;
}

int main(int argc, char **argv) {
  const auto began = std::chrono::steady_clock::now();
  size_t samples = 0;
  for (int v = 0; v < VibeCount; ++v) {
    const Audio audio = perform(v);
    samples += audio.size();
    const float level = loudness(audio);
    int peak = 0;
    size_t limited = 0;
    double sum = 0;
    for (int s : audio) {
      peak = std::max(peak, abs(s));
      limited += abs(s) > 31500;
      sum += s;
    }
    printf("%-9s %5.1f s, level %5.0f, peak %5d, limited %.2f%%\n", vibes[v].name,
           audio.size() / float(Rate), level, peak, 100.0 * limited / audio.size());
    assert(level > 3000 && level < 16000);        // loud enough, not a wall of noise
    assert(limited < audio.size() / 50);          // clean most of the time
    assert(fabs(sum / audio.size()) < 600);       // no steady current in the buzzer
    assert(strlen(vibes[v].name) <= 8);
    if (argc > 1)
      save(std::string(argv[1]) + "/synth-" + vibes[v].name + ".wav", audio);
  }
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
  printf("%.0f ns per sample on this computer\n", took * 1e9 / samples);

  // It keeps time: four bars of four on the floor are 16 kicks.
  synth.start(0);
  playSteps(63.5f);
  assert(synth.kicks == 16 && synth.step == 63);

  // The player's own beat plays what was put in, joins the others once there is
  // something in it, and survives a restart.
  synth.start(0);
  synth.beat = NoDrums;
  synth.nextBeat();
  assert(synth.beat == 0);
  synth.own[KickRow] = 1 << 0 | 1 << 3 | 1 << 10;
  synth.own[SnareRow] = 1 << 7;
  synth.beat = NoDrums;
  synth.nextBeat();
  assert(synth.beat == Own);
  synth.start(1);
  assert(synth.hasOwn() && synth.beat != Own);
  synth.beat = Own;
  playSteps(63.5f);
  assert(synth.kicks == 12 && synth.snares == 4);
  // A roll is two hats, with or without one in the hat's row.
  synth.start(0);
  synth.beat = Own;
  memset(synth.own, 0, sizeof(synth.own));
  synth.own[RollRow] = 1 << 4;
  int rises = 0;
  float level = 0;
  for (int i = 0; i < 160; ++i) {
    playSteps(0.1f);
    rises += synth.hatLevel > level + 0.1f;
    level = synth.hatLevel;
  }
  assert(rises == 2);
  synth.start(0);

  // A press sounds within two blocks, even between steps, and holding goes on.
  playSteps(0.3f);
  const uint32_t before = synth.notes;
  synth.controls.lead = true;
  synth.controls.across = 1;
  play(2.0f * Block / Rate);
  assert(synth.notes == before + 1 && synth.lastNote == Degrees - 1);
  playSteps(8);
  assert(synth.notes >= before + 7);
  synth.controls.lead = false;

  // Notes played while recording come back. An empty recording wipes them.
  synth.start(0);
  synth.record(true);
  playSteps(3.5f);
  synth.controls.lead = true;
  play(0.02f);
  synth.controls.lead = false;
  playSteps(2);
  synth.record(false);
  assert(synth.notes == 1);
  playSteps(64);
  assert(synth.notes == 3);
  synth.record(true);
  playSteps(1);
  synth.record(false);
  playSteps(64);
  assert(synth.notes == 3);

  // A drop comes on a beat after a moment of near silence, and starts the song over.
  synth.start(5);
  playSteps(5.2f);
  synth.controls.lead = synth.controls.wub = true;
  playSteps(20);
  const float building = loudness(playSteps(2));
  synth.controls.lead = synth.controls.wub = false;
  playSteps(0.1f);
  assert(synth.breath && !synth.drops);
  while (synth.breath)
    playSteps(0.05f);
  assert(synth.drops == 1 && synth.step == 0 && synth.dropSteps == 2 * Bar);
  assert(loudness(playSteps(4)) > building * 0.8f);
  // A short touch of both buttons is not a build.
  synth.start(5);
  synth.controls.lead = synth.controls.wub = true;
  playSteps(2);
  synth.controls.lead = synth.controls.wub = false;
  playSteps(8);
  assert(!synth.drops && synth.build == 0);

  // Tilting opens the filters: more change from sample to sample.
  float edge[2];
  for (int i = 0; i < 2; ++i) {
    synth.start(0);
    synth.beat = NoDrums;
    synth.controls.bright = i ? 1 : -1;
    playSteps(8);
    const Audio audio = playSteps(32);
    double sum = 0;
    for (size_t n = 1; n < audio.size(); ++n)
      sum += abs(audio[n] - audio[n - 1]);
    edge[i] = sum / audio.size() / loudness(audio);
  }
  assert(edge[1] > 1.4f * edge[0]);

  // Whatever anyone does, it keeps running.
  Random hands(7);
  synth.start(0);
  for (int i = 0; i < 1500; ++i) {
    synth.controls = {hands.below(2) == 0, hands.below(3) == 0, hands.below(300) * 0.01f - 1.5f,
                      hands.below(300) * 0.01f - 1.5f};
    switch (hands.below(12)) {
      case 0: synth.nextBeat(); break;
      case 1: synth.setVibe(synth.vibe + 1); break;
      case 2: synth.fill(); break;
      case 3: synth.record(!synth.recording); break;
    }
    const Audio audio = playSteps(hands.below(100) * 0.03f + 0.01f);
    assert(std::isfinite(synth.kickLevel + synth.leadLevel + synth.bassLevel + synth.chordLevel));
    (void)audio;
  }
  synth.controls = {};
  assert(loudness(playSteps(16)) > 500); // not stuck at silence or a constant
  puts("Synth keeps time, loops, builds and drops");
}
