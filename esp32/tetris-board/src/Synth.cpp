#include "Synth.h"
#include <new>
#include <string.h>

namespace Synth {
namespace {
constexpr float Pi = 3.14159265f;
constexpr float PerSample = 1.0f / Rate;

constexpr uint16_t hits(const char *pattern, int i = 0) {
  return i == Bar ? 0 : (pattern[i] == 'x') << i | hits(pattern, i + 1);
}
constexpr int8_t R = Rest;
constexpr float wubSpeeds[WubRates] = {1, 1.5f, 2, 3, 4}; // per beat
}

const Beat beats[BeatCount] = {
    {"FLOOR", {hits("x...x...x...x..."), hits("....x.......x..."),
     hits("x.xxx.xxx.xxx.xx"), hits("..x...x...x...x."), 0}},
    {"BREAK", {hits("x.x.......xx...."), hits("....x..x.x..x..x"),
     hits("x.x.x.x.x.x.x.x."), hits("..............x."), 0}},
    {"TRAP", {hits("x.....x..xx....."), hits("........x......."),
     hits("x.x.x.xxx.x.xxx."), hits("..........x....."), hits("......xx....xx..")}},
    {"BOOM BAP", {hits("x......x..x....."), hits("....x.......x..x"),
     hits("x.x.x.x.x.x.x.x."), hits(".......x........"), 0}},
    {"HALF", {hits("x..x......x....."), hits("........x......."),
     hits("..x...x...x..xx."), hits("......x........."), hits(".............x..")}},
    {"GALLOP", {hits("x..xx..xx..xx.x."), hits("....x.......x..."),
     hits("x.xxx.xxx.xxx.xx"), 0, 0}},
    {"NO DRUMS", {0, 0, 0, 0, 0}},
};

const Vibe vibes[VibeCount] = {
    // Night drive: octave bass and wide chords that breathe with the kick.
    {"NEON", 112, 0, 45, {0, 2, 3, 5, 7, 8, 10}, {0, 3, 5, 7, 10}, {0, 5, 2, 6}, false, 0,
     Wave::Saw, {0, 2, 4, 5, 4, 2, 3, 1},
     {0, 0, 7, 0, 0, 0, 7, 0, 0, 0, 7, 0, 0, 7, 4, 7}, 0.13f, 1.2f,
     hits("x......x..x....."), 0.5f, false},
    // One nervous bass line, and a filter that screams.
    {"ACID", 127, 0, 40, {0, 1, 3, 5, 7, 8, 10}, {0, 3, 5, 7, 10}, {0, 0, 1, 0}, false, 0,
     Wave::Pulse, {0, 0, 5, 0, 3, 0, 5, 2},
     {0, R, 0, 7, R, 0, 1, 0, 7, R, 0, 8, R, 0, 3, -1}, 0.16f, 6,
     hits("..x...x...x..x.."), 0.07f, false},
    // Dark and slow under fast hats, with bells.
    {"MIDNIGHT", 140, 0, 42, {0, 2, 3, 5, 7, 8, 11}, {0, 3, 5, 7, 11}, {0, 0, 5, 4}, false, 2,
     Wave::Bell, {0, R, 2, R, 4, 3, R, 1},
     {0, R, R, R, R, R, 0, R, R, 0, 2, R, R, R, 4, R}, 0.55f, 0.8f,
     hits("x..............."), 0.9f, false},
    // Rainy window, warm chords, lazy swing.
    {"LOFI", 82, 0.22f, 41, {0, 2, 3, 5, 7, 9, 10}, {0, 3, 5, 7, 10}, {0, 3, 6, 4}, true, 3,
     Wave::Soft, {0, R, 1, 2, R, 3, 1, R},
     {0, R, R, R, R, R, 0, R, R, 4, R, R, 6, R, R, 2}, 0.35f, 0.7f,
     hits("x.....x...x....."), 0.45f, false},
    // Coins, castles, boss fights.
    {"ARCADE", 150, 0, 48, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 4, 7, 9}, {0, 4, 5, 3}, false, 5,
     Wave::Pulse, {0, 2, 4, 5, 7, 5, 4, 2},
     {0, R, 7, R, 0, R, 7, R, 4, R, 7, R, 0, 2, 4, 7}, 0.09f, 0.8f,
     hits("x...x...x...x..."), 0.3f, true},
    // Mostly bass.
    {"DUBSTEP", 140, 0, 38, {0, 2, 3, 5, 7, 8, 10}, {0, 3, 5, 6, 10}, {0, 0, 5, 6}, false, 4,
     Wave::Saw, {0, 3, 5, 3, 7, 5, 3, R},
     {0, R, R, 0, R, R, 0, R, R, R, 0, R, 7, R, R, R}, 0.3f, 2.5f,
     hits("....x......x...."), 0.12f, false},
};

namespace {
float clamp(float v, float low, float high) { return v < low ? low : v > high ? high : v; }
float hertz(int midi) { return 440 * exp2f((midi - 69) / 12.0f); }
// What to multiply by each sample to fade to a third in this time.
float fading(float seconds) { return 1 - 1 / (seconds * Rate); }

inline void turn(float &phase, float amount) {
  phase += amount;
  if (phase >= 1)
    phase -= 1;
}
// Phases run from 0 to 1.
inline float sine(float phase) {
  const float x = 2 * phase - 1;
  const float rough = 4 * x * (1 - fabsf(x));
  return -rough * (0.775f + 0.225f * fabsf(rough));
}
// Rounds off the jump in a saw or pulse, which would sound harsh and out of tune.
inline float smoothing(float phase, float inc) {
  if (phase < inc) {
    const float t = phase / inc;
    return t + t - t * t - 1;
  }
  if (phase > 1 - inc) {
    const float t = (phase - 1) / inc;
    return t * t + t + t + 1;
  }
  return 0;
}
inline float saw(float phase, float inc) { return 2 * phase - 1 - smoothing(phase, inc); }
inline float pulse(float phase, float inc, float width) {
  float other = phase + 1 - width;
  if (other >= 1)
    other -= 1;
  return (phase < width ? 1.0f : -1.0f) + smoothing(phase, inc) - smoothing(other, inc);
}
inline float rounded(float x) { // soft limit at 1
  x = clamp(x, -1.5f, 1.5f);
  return x - x * x * x * (4 / 27.0f);
}
}

void Filter::tune(float hz, float resonance) {
  const float g = tanf(Pi * clamp(hz, 30, Rate * 0.42f) * PerSample), k = 1 / resonance;
  a1 = 1 / (1 + g * (g + k));
  a2 = g * a1;
  a3 = g * a2;
}

// ---- Song ----

void Engine::start(int which) {
  uint16_t kept[RowCount];
  memcpy(kept, own, sizeof(own));
  // Cleared in place. A temporary copy would not fit on the board's stack.
  new (this) Engine();
  memcpy(own, kept, sizeof(own));
  noiseState = 0x9E3779B9;
  step = 4 * Bar - 1; // the first step to play is 0
  crashNext = true;
  degree = Degrees / 2;
  for (int8_t &note : loop)
    note = -1;
  body = 1;
  snareBand.tune(1900, 0.9f);
  setVibe(which);
  beat = song().beat;
}

void Engine::setVibe(int index) {
  // A beat the player picked stays. One that came with the old vibe does not.
  const bool picked = beat != song().beat;
  vibe = index % VibeCount;
  if (!picked)
    beat = song().beat;
  echoLength = int(clamp(3 * stepLength() / 2, 100, EchoSize));
  echoAt %= echoLength;
  leadFade = fading(song().lead == Wave::Bell ? 0.32f : 0.17f);
  bassFade = fading(song().bassDecay);
  chordFade = fading(song().stabDecay);
}

bool Engine::hasOwn() const {
  for (uint16_t row : own)
    if (row)
      return true;
  return false;
}

void Engine::nextBeat() { beat = (beat + 1) % (hasOwn() ? BeatCount + 1 : BeatCount); }

float Engine::stepLength() const { return Rate * 15.0f / song().bpm; }

int Engine::inScale(int degree) const {
  const int octave = (degree + 70) / 7 - 10;
  return song().root + 12 * octave + song().scale[(degree + 70) % 7];
}

int Engine::inFive(int degree) const {
  return song().root + 24 + 12 * (degree / 5) + song().five[degree % 5];
}

void Engine::fill() {
  if (!fillLeft && build == 0 && !breath)
    fillLeft = Bar - step % Bar - 1 < 4 ? 2 * Bar - step % Bar - 1 : Bar - step % Bar - 1;
}

void Engine::record(bool on) {
  if (on == recording)
    return;
  recording = on;
  if (on) {
    wrote = false;
  } else if (!wrote) {
    for (int8_t &note : loop)
      note = -1;
  }
}

// ---- Starting sounds ----

void Engine::hitKick(float level) {
  kick = {0, 52, 1700, 260, level, fading(0.12f)};
  ++kicks;
}
void Engine::hitTom(float hz) { tom = {0, hz, 900, hz, 0.8f, fading(0.09f)}; }
void Engine::hitSnare(float level) {
  snareLevel = level;
  snareDecay = fading(0.075f);
  snarePhase = 0;
  ++snares;
}
void Engine::hitHat(float level, float seconds) {
  hatLevel = level;
  hatDecay = fading(seconds);
}
void Engine::hitCrash() { crashLevel = 1; }

void Engine::hear(int row) {
  switch (row) {
    case KickRow: return hitKick(1);
    case SnareRow: return hitSnare(0.95f);
    case OpenRow: return hitHat(0.7f, 0.09f);
    case RollRow: halfHat = true; // and the second one follows
    default: return hitHat(0.6f, 0.018f);
  }
}

void Engine::leadNote(int which) {
  lastNote = which < 0 ? 0 : which;
  leadStepSize = hertz(inFive(lastNote)) * PerSample;
  leadEnv = 1;
  ++notes;
}

void Engine::bassNote(int midi) {
  bassTarget = hertz(midi) * PerSample;
  if (bassEnv < 0.05f || song().squelch < 2)
    bassInc = bassTarget; // only the squelchy basses slide
  bassEnv = 1;
}

void Engine::chordNotes() {
  chordVoices = song().seventh ? 4 : 3;
  for (int i = 0; i < chordVoices; ++i) {
    int midi = inScale(chordRoot() + 2 * i) + 12;
    while (midi < 60) // a small speaker plays nothing lower
      midi += 12;
    while (midi > 77)
      midi -= 12;
    chordInc[i] = hertz(midi) * PerSample;
  }
  chordEnv = 1;
}

void Engine::drop() {
  breath = false;
  step = 0; // the song starts over on the drop
  dropSteps = 2 * Bar;
  ++drops;
  fillLeft = 0;
  crashNext = true;
}

// ---- Every step ----

void Engine::drumStep(int s) {
  const uint16_t *drums = rows();
  const uint16_t bit = 1 << s;
  halfHat = halfSnare = false;
  if (build > 0) { // a roll that keeps doubling
    const int every = build < 0.3f ? 4 : build < 0.6f ? 2 : 1;
    if (s % every == 0)
      hitSnare(0.35f + 0.55f * build);
    halfSnare = build > 0.85f;
    if (s % 4 == 0 && build < 0.85f)
      hitKick(0.9f);
    return;
  }
  if (crashNext && s == 0) {
    hitCrash();
    crashNext = false;
    if (dropSteps)
      hitKick(1);
  }
  if (fillLeft) {
    --fillLeft;
    crashNext = true;
    if (s % 4 == 0)
      hitKick(1);
    if (s % 3 == 1)
      hitSnare(0.9f);
    else
      hitTom(440 - 18 * s);
    halfSnare = s > 12;
    return;
  }
  if (drums[KickRow] & bit)
    hitKick(s % 4 ? 0.85f : 1);
  if (drums[SnareRow] & bit)
    hitSnare(s % 4 ? 0.45f : 0.95f);
  if (drums[OpenRow] & bit)
    hitHat(0.7f, 0.09f);
  else if ((drums[HatRow] | drums[RollRow]) & bit)
    hitHat(s % 4 == 2 ? 0.6f : 0.4f, 0.018f);
  halfHat = drums[RollRow] & bit;
}

void Engine::leadStep() {
  const int at = step % LoopSteps;
  if (sincePress < 0.6f * stepLength())
    return; // the press itself just played, and may already be in the loop
  if (controls.lead) {
    const int8_t jump = song().arp[arpAt++ % 8];
    if (jump == Rest)
      return;
    leadNote(degree + jump + int(build * 5));
    if (recording && build == 0) {
      loop[at] = lastNote;
      wrote = true;
    }
  } else if (loop[at] >= 0) {
    leadNote(loop[at]);
  }
}

void Engine::onStep() {
  step = (step + 1) % (4 * Bar);
  if (breath) {
    if (step % 4)
      return;
    drop();
  } else if (dropSteps) {
    --dropSteps;
  }
  const int s = step % Bar;
  drumStep(s);
  leadStep();

  const int8_t low = song().bass[s];
  if (low != Rest && build < 0.5f)
    bassNote(inScale(chordRoot() + low));
  // During a build the chord hammers on every other step.
  if (build > 0 ? s % 2 == 0 : (song().stabs >> s & 1) || (dropSteps && s % 8 == 0))
    chordNotes();
}

// ---- Every block ----

void Engine::control() {
  constexpr float Tick = float(Block) / Rate; // seconds
  ++blocks;
  stepLeft -= Block;
  const float late = song().swing * stepLength();
  if (stepLeft <= 0) {
    onStep();
    stepLeft += stepLength() + (step % 2 ? -late : late);
  }
  within = clamp(1 - stepLeft / stepLength(), 0, 1);
  if (within >= 0.5f) {
    if (halfHat)
      hitHat(0.45f, 0.015f);
    if (halfSnare)
      hitSnare(0.7f);
    halfHat = halfSnare = false;
  }

  // The nearest note, but it takes a clear move to leave the current one.
  const float reach = (clamp(controls.across, -1, 1) + 1) * 0.5f * (Degrees - 1);
  if (fabsf(reach - degree) > 0.65f)
    degree = int(reach + 0.5f);
  const float speed = (clamp(controls.across, -1, 1) + 1) * 0.5f * (WubRates - 1);
  if (fabsf(speed - wubRate) > 0.65f)
    wubRate = int(speed + 0.5f);

  sincePress += Block;
  if (controls.lead && !wasLead && !controls.wub) { // answer a press at once
    arpAt = 1;
    sincePress = 0;
    leadNote(degree);
    if (recording) {
      loop[(step + (within > 0.5f)) % LoopSteps] = degree;
      wrote = true;
    }
  }
  wasLead = controls.lead;

  if (controls.lead && controls.wub && !breath) {
    build = fminf(1, build + Block / (stepLength() * 2 * Bar));
  } else if (build > 0) {
    breath = build > 0.2f; // too short to deserve a drop
    build = 0;
  }

  bright += (clamp(controls.bright, -1, 1) - bright) * 0.03f;
  const float open = exp2f(bright * 1.7f + build * 1.5f + (dropSteps ? 0.5f : 0));
  gain += (1 - gain) * 0.02f;
  body += ((breath ? 0 : editing ? 0.3f : 1) - body) * 0.08f;

  // Lead
  const float sway = sincePress > Rate * 0.4f && controls.lead ? 0.007f : 0;
  leadBend = 1 + sway * sinf(blocks * Tick * 2 * Pi * 5.5f);
  leadFilter.tune((song().lead == Wave::Soft ? 900 : 1300) * open * (0.6f + 2.2f * leadEnv),
                  song().lead == Wave::Pulse ? 2.2f : 1.3f);
  // Bass
  bassInc += (bassTarget - bassInc) * 0.09f;
  bassFilter.tune((220 + 1900 * bassEnv * bassEnv) * open, song().squelch);
  // Chords. As one voice, it moves on every 20 ms or so.
  chordFilter.tune((700 + 1500 * chordEnv) * open, 1);

  // Wobble bass, held by the player or let loose by a drop
  const bool dropping = dropSteps > 0;
  const bool wub = (controls.wub && !controls.lead) || dropping;
  static constexpr uint8_t dance[] = {2, 4, 3, 4, 2, 1, 4, 3}; // speeds during a drop
  const int rate = controls.wub ? wubRate : dance[step / 4 % 8];
  const float beatsIn = (step % 8 + within) * 0.25f;
  wobble = 0.5f - 0.5f * cosf(2 * Pi * beatsIn * wubSpeeds[rate]);
  wubGlow += ((wub ? 1 : 0) - wubGlow) * 0.06f;
  int root = inScale(chordRoot());
  while (root < 40)
    root += 12;
  wubInc = hertz(root) * PerSample;
  wubFilter.tune(170 * exp2f(4.4f * wobble) * open, 2.6f);

  // Rising noise and a rising note
  riserFilter.tune(500 + 5500 * build * build, 2.5f);
  riserInc = hertz(song().root + 24) * exp2f(2 * build) * PerSample;
  // Never zero: the buzzer cannot play the lows, and they would take the room
  // of what it can.
  thinning = 0.045f + build * build * 0.18f;

  kickLevel = kick.level;
  leadLevel = leadGlow;
  bassLevel = fmaxf(bassGlow, wubGlow * wobble);
  chordLevel = chordGlow;
}

// ---- Every sample ----

float Engine::Drum::next() {
  if (level < 0.002f)
    return 0;
  turn(phase, (base + fast + slow) * PerSample);
  fast *= 0.9930f;
  slow *= 0.9991f;
  level *= decay;
  return sine(phase) * level;
}

inline float Engine::noise() {
  noiseState ^= noiseState << 13;
  noiseState ^= noiseState >> 17;
  noiseState ^= noiseState << 5;
  return int32_t(noiseState) * (1 / 2147483648.0f);
}

float Engine::sample() {
  const float hiss = noise(), sizzle = (hiss - lastNoise) * 0.5f;
  lastNoise = hiss;

  float drums = 1.1f * kick.next() + tom.next();
  if (snareLevel > 0.002f) {
    snareBand.run(hiss);
    turn(snarePhase, (190 + 260 * snareLevel) * PerSample);
    drums += snareLevel * (1.1f * snareBand.band + 0.25f * sizzle) +
             0.5f * snareLevel * snareLevel * sine(snarePhase);
    snareLevel *= snareDecay;
  }
  hatLevel *= hatDecay;
  crashLevel *= 0.99993f;
  drums += sizzle * (0.55f * hatLevel + 0.6f * crashLevel);

  const Vibe &v = song();
  // Lead
  float lead = 0;
  leadEnv *= leadFade;
  leadGlow += (leadEnv - leadGlow) * 0.03f; // no click at the start
  if (leadGlow > 0.002f) {
    const float inc = leadStepSize * leadBend;
    turn(leadPhase[0], inc);
    switch (v.lead) {
      case Wave::Saw:
        turn(leadPhase[1], inc * 1.007f);
        lead = 0.5f * (saw(leadPhase[0], inc) + saw(leadPhase[1], inc));
        break;
      case Wave::Pulse:
        lead = 0.6f * pulse(leadPhase[0], inc, 0.27f);
        break;
      case Wave::Bell: {
        turn(leadPhase[1], fminf(inc * 3.5f, 0.45f));
        float bent = leadPhase[0] + 0.28f * leadEnv * sine(leadPhase[1]);
        bent -= floorf(bent);
        lead = 0.8f * sine(bent);
        break;
      }
      case Wave::Soft:
        lead = 0.75f * sine(leadPhase[0]) + 0.2f * pulse(leadPhase[0], inc, 0.5f);
        break;
    }
    leadFilter.run(lead);
    lead = leadFilter.low * leadGlow;
  }
  // Bass
  float bass = 0;
  bassEnv *= bassFade;
  bassGlow += (bassEnv - bassGlow) * 0.03f;
  if (bassGlow > 0.002f && wubGlow < 0.95f) {
    turn(bassPhase, bassInc);
    bassFilter.run(0.7f * saw(bassPhase, bassInc) + 0.3f * pulse(bassPhase, bassInc, 0.4f));
    bass = rounded(1.6f * bassFilter.low * bassGlow) * (1 - wubGlow);
  }
  // Wobble bass
  float wub = 0;
  if (wubGlow > 0.002f) {
    turn(wubPhase[0], wubInc);
    turn(wubPhase[1], wubInc * 1.009f);
    wubFilter.run(0.6f * saw(wubPhase[0], wubInc) + 0.6f * saw(wubPhase[1], wubInc));
    wub = rounded(1.9f * (wubFilter.low + 0.5f * wubFilter.band)) * wubGlow;
  }
  // Chords
  float chord = 0;
  chordEnv *= chordFade;
  chordGlow += (chordEnv - chordGlow) * 0.02f;
  if (chordGlow > 0.002f && chordVoices) {
    if (v.chip) {
      const int i = blocks / 16 % chordVoices;
      turn(chordPhase[0], chordInc[i]);
      chord = 1.3f * pulse(chordPhase[0], chordInc[i], 0.25f);
    } else {
      for (int i = 0; i < chordVoices; ++i) {
        turn(chordPhase[i], chordInc[i]);
        chord += saw(chordPhase[i], chordInc[i]);
      }
    }
    chordFilter.run(chord * 0.4f);
    chord = chordFilter.low * chordGlow;
  }
  float riser = 0;
  if (build > 0) {
    riserFilter.run(hiss);
    turn(riserPhase, riserInc);
    riser = build * (0.7f * riserFilter.band + 0.18f * saw(riserPhase, riserInc));
  }

  // The kick pushes everything else down, and it swells back: the "pump".
  const float duck = (1 - 0.75f * kick.level) * body;
  const float tuned = 0.55f * lead + 0.55f * bass + 0.62f * wub + 0.42f * chord;
  // The echo runs at half the sample rate, which also makes it duller.
  if (odd) {
    const float sent = 0.5f * (echoIn + 0.55f * lead + 0.25f * chord);
    echoOut = echoNext;
    echoNext = echo[echoAt] * (1 / 32768.0f);
    echo[echoAt] = int16_t(clamp(sent * body + 0.48f * echoNext, -0.99f, 0.99f) * 32767);
    if (++echoAt >= echoLength)
      echoAt = 0;
  } else {
    echoIn = 0.55f * lead + 0.25f * chord;
  }
  const float heardEcho = odd ? 0.5f * (echoOut + echoNext) : echoNext;

  float mix = 0.8f * drums + duck * tuned + 0.5f * heardEcho + riser;
  thin += (mix - thin) * thinning; // follows the lows, so they can be taken away
  mix -= thin;
  mix = rounded(1.4f * mix * gain);
  odd = !odd;
  if (odd)
    scope[scopeAt++] = int8_t(mix * 127);
  return mix;
}

void Engine::render(int16_t *out, int count) {
  static_assert(ScopeSize == 256, "scopeAt wraps by itself");
  while (count--) {
    if (untilControl == 0) {
      control();
      untilControl = Block;
    }
    --untilControl;
    *out++ = int16_t(sample() * 32000);
  }
}
}
