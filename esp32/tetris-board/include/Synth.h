#pragma once

#include <math.h>
#include <stdint.h>
#include "Random.h"

// A groovebox: drums, bass, chords and a lead that always fit together, mixed
// into one stream of samples. Free of hardware so tests can listen to it.
namespace Synth {
constexpr int Rate = 24000;    // samples per second
constexpr int Block = 32;      // samples between looks at the controls
constexpr int Bar = 16;        // steps
constexpr int LoopSteps = 2 * Bar;
constexpr int Degrees = 13;    // lead notes within reach of a tilt
constexpr int WubRates = 5;

// The drums of a beat. A roll is two quick hats in one step.
enum : int { KickRow, SnareRow, HatRow, OpenRow, RollRow, RowCount };

struct Beat {
  const char *name; // up to 8 characters
  uint16_t rows[RowCount]; // a bit per step
};
constexpr int BeatCount = 7;
extern const Beat beats[BeatCount];
constexpr int NoDrums = BeatCount - 1;
constexpr int Own = BeatCount; // the beat the player makes, after the others

enum class Wave : uint8_t { Saw, Pulse, Bell, Soft };

// A style of music. Everything played in it stays in its scale.
struct Vibe {
  const char *name; // up to 8 characters
  uint8_t bpm;
  float swing;      // how late every second step is, as part of a step
  uint8_t root;     // MIDI note of the bass
  int8_t scale[7], five[5]; // semitones. The lead only uses the five.
  int8_t chords[4]; // a scale degree for each bar
  bool seventh;     // four notes in a chord instead of three
  uint8_t beat;     // the one it starts with
  Wave lead;
  int8_t arp[8];    // steps through the five while the lead is held
  int8_t bass[Bar]; // scale degrees above the chord
  float bassDecay, squelch;     // seconds, and filter resonance
  uint16_t stabs;   // steps that play the chord
  float stabDecay;
  bool chip;        // chords as one voice racing through their notes
};
constexpr int VibeCount = 6;
extern const Vibe vibes[VibeCount];
constexpr int8_t Rest = 99;

struct Controls {
  bool lead, wub;  // both at once build up to a drop
  float across;    // -1 to 1: the lead's pitch or the wobble's speed
  float bright;    // -1 to 1: the filters
};

struct Filter { // two poles, stable at any setting
  void tune(float hz, float resonance);
  void run(float in) {
    const float v3 = in - s2;
    band = a1 * s1 + a2 * v3;
    low = s2 + a2 * s1 + a3 * v3;
    s1 = 2 * band - s1;
    s2 = 2 * low - s2;
  }
  float low, band;

private:
  float s1, s2, a1, a2, a3;
};

class Engine {
public:
  void start(int vibe); // keeps the player's own beat
  void render(int16_t *out, int count);

  void nextBeat(); // leaves out the player's own until there is one
  void setVibe(int index);
  void fill(); // drums run wild until the next bar
  // Lead notes played while recording repeat every two bars. Recording
  // without playing any wipes them.
  void record(bool on);

  const uint16_t *rows() const { return beat == Own ? own : beats[beat].rows; }
  const char *beatName() const { return beat == Own ? "MY BEAT" : beats[beat].name; }
  bool hasOwn() const;
  void hear(int row); // one hit, right now

  Controls controls;
  uint16_t own[RowCount];
  bool editing; // turns everything but the drums down

  // For the picture:
  int vibe, beat;
  int step;         // 0 to 63: four bars
  float within;     // 0 to 1 through the step
  bool recording;
  int8_t loop[LoopSteps]; // lead degrees, -1 for none
  int degree;       // the lead note under the player's hand
  int wubRate;      // index of the wobble's speed
  float wobble;     // 0 to 1, the wobble's filter right now
  float build;      // 0 to 1 while both are held
  bool breath;      // the silence before a drop
  int dropSteps;    // left of a drop
  float kickLevel, snareLevel, hatLevel, leadLevel, bassLevel, chordLevel; // 0 to 1
  uint32_t kicks, snares, notes, drops; // counts since the start
  int lastNote;     // degree of the newest lead note
  static constexpr int ScopeSize = 256;
  int8_t scope[ScopeSize]; // what is sounding, at half the sample rate
  uint8_t scopeAt;         // the oldest sample

private:
  void control();
  void onStep();
  void drumStep(int s);
  void leadStep();
  void leadNote(int degree);
  void bassNote(int midi);
  void chordNotes();
  void hitKick(float level);
  void hitTom(float hz);
  void hitSnare(float level);
  void hitHat(float level, float seconds);
  void hitCrash();
  void drop();
  float stepLength() const;
  int chordRoot() const { return song().chords[step / Bar]; }
  int inScale(int degree) const;
  int inFive(int degree) const;
  const Vibe &song() const { return vibes[vibe]; }
  float sample();
  float noise();

  struct Drum { float phase, base, fast, slow, level, decay; float next(); };
  Drum kick, tom;
  Filter snareBand, leadFilter, bassFilter, chordFilter, wubFilter, riserFilter;
  float snareDecay, snarePhase, hatDecay, crashLevel;
  float lastNoise;
  uint32_t noiseState;

  float stepLeft;   // samples
  bool halfHat, halfSnare, wasLead, wrote, crashNext;
  float sincePress; // samples
  int arpAt, fillLeft;
  uint32_t blocks;
  int untilControl;

  float leadPhase[2], leadStepSize, leadEnv, leadGlow, leadBend, leadFade;
  float bassPhase, bassInc, bassTarget, bassEnv, bassGlow, bassFade;
  float chordPhase[4], chordInc[4], chordEnv, chordGlow, chordFade;
  int chordVoices;
  float wubPhase[2], wubInc, wubGlow;
  float riserPhase, riserInc;
  float bright, gain, body; // body: everything that is not a drum
  float thin, thinning;     // removes bass while building

  static constexpr int EchoSize = 6600; // at half the sample rate
  int16_t echo[EchoSize];
  int echoAt, echoLength;
  float echoIn, echoOut, echoNext;
  bool odd;
};
}
