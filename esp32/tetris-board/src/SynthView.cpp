#include "SynthView.h"

namespace Synth {
namespace {
constexpr int Width = 64, Height = 128;
constexpr int MidX = 32, MidY = 54;
constexpr float Turn = 6.2831853f;
constexpr float StepRing = 26.5f, LoopRing = 30.5f;

// Thresholds that turn a brightness of 0 to 16 into black and white.
constexpr uint8_t Pattern[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

uint8_t *frame;
enum Ink { Black, White, Flip };

// The panel is mounted sideways: a screen column is a run of bytes.
void dot(int x, int y, Ink ink = White) {
  if (unsigned(x) >= unsigned(Width) || unsigned(y) >= unsigned(Height))
    return;
  uint8_t &byte = frame[(63 - x) / 8 * 128 + y];
  const uint8_t bit = 1 << ((63 - x) & 7);
  byte = ink == White ? byte | bit : ink == Black ? byte & ~bit : byte ^ bit;
}
void shade(int x, int y, int level) {
  dot(x, y, level > Pattern[y & 3][x & 3] ? White : Black);
}
void box(int x, int y, int w, int h, Ink ink = White) {
  for (int i = 0; i < w; ++i)
    for (int j = 0; j < h; ++j)
      dot(x + i, y + j, ink);
}
void line(float x1, float y1, float x2, float y2, Ink ink = White) {
  const float dx = x2 - x1, dy = y2 - y1;
  const int n = int(fmaxf(fabsf(dx), fabsf(dy))) + 1;
  if (n > 400)
    return;
  for (int i = 0; i <= n; ++i)
    dot(int(floorf(x1 + dx * i / n + 0.5f)), int(floorf(y1 + dy * i / n + 0.5f)), ink);
}
void sprite(int x, int y, int width, const char *art) {
  for (int i = 0; art[i]; ++i)
    if (art[i] == '#')
      dot(x + i % width, y + i / width);
}
uint32_t mix(uint32_t n) { // repeatable scatter for details that need no state
  n = (n ^ 61) ^ (n >> 16);
  n *= 9;
  n ^= n >> 4;
  n *= 0x27d4eb2d;
  return n ^ (n >> 15);
}
float fraction(float v) { return v - floorf(v); }
float clamp(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

// Time in beats since the song began. It repeats after four bars.
float beatsIn(const Engine &e) { return (e.step + e.within) * 0.25f; }

// Turns everything between two circles inside out.
void flipRing(float from, float to) {
  for (int y = 0; y < Height; ++y) {
    const float dy = y - MidY, big = to * to - dy * dy, small = from * from - dy * dy;
    if (big <= 0)
      continue;
    const int outer = int(fminf(sqrtf(big), Width)), inner = small > 0 ? int(sqrtf(small)) : -1;
    for (int d = inner + 1; d <= outer; ++d) {
      dot(MidX + d, y, Flip);
      if (d)
        dot(MidX - d, y, Flip);
    }
  }
}
}

void View::reset(const Engine &e) {
  *this = {};
  notes = e.notes;
  snares = e.snares;
  kicks = e.kicks;
  drops = e.drops;
}

// ---- One world for each vibe ----

// A sunset over a grid that rolls toward you, one line per beat.
void View::neon(const Engine &e) {
  const float slope = lean * 0.22f, horizon = 88;
  for (int i = 0; i < 26; ++i) { // stars glitter with the hats
    const uint32_t n = mix(i + 77);
    if (i < 12 || e.hatLevel > (n >> 20 & 7) * 0.1f)
      dot(n & 63, 8 + (n >> 6) % 76);
  }
  for (int x = 0; x < Width; ++x) { // hills jump with the bass
    const float hill = 3 + 3 * sinf(x * 0.31f + 1) + 3 * sinf(x * 0.13f);
    const int top = horizon + slope * (x - MidX) - fmaxf(0, hill) * (0.6f + e.bassLevel);
    const int foot = horizon + slope * (x - MidX);
    for (int y = top; y <= foot; ++y)
      dot(x, y, y == top || y == foot ? White : Black);
    for (int y = foot + 1; y < Height; ++y)
      dot(x, y, Black);
  }
  const float rolled = fraction(beatsIn(e));
  for (int i = 0; i < 5; ++i) {
    const float far = i + 1 - rolled, y = horizon + 40 / (far + 0.02f) - 5;
    if (y < Height + 12 && y > horizon)
      line(0, y - slope * MidX, 63, y + slope * MidX);
  }
  for (int i = -5; i <= 5; ++i)
    line(MidX + i * 6 - lean * 4, horizon + slope * i * 6, MidX + i * 21 - lean * 26, Height);
}

// Shapes fly out of the middle, turning. Every bar they gain a corner.
void View::acid(const Engine &e) {
  const int corners = 3 + e.step / Bar;
  const float flown = fraction(beatsIn(e) * 0.5f) * 2;
  for (int i = 0; i < 8; ++i) {
    const float size = 9 * exp2f((i + flown) * 0.5f);
    const float angle = spin + (i + flown) * (0.22f + lean * 0.3f);
    for (int c = 0; c < corners; ++c) {
      const float a = angle + Turn * c / corners, b = angle + Turn * (c + 1) / corners;
      if (size < 130)
        line(MidX + size * sinf(a), MidY + size * cosf(a), MidX + size * sinf(b),
             MidY + size * cosf(b));
    }
  }
}

// Rain that leans with the board, puddles, and lightning on the snare.
void View::midnight(const Engine &e) {
  for (int i = 0; i < 34; ++i) {
    const uint32_t n = mix(i);
    const float speed = 70 + (n >> 8 & 63), fall = fraction(time * speed / 140 + (n >> 16 & 255) / 256.0f);
    const float y = fall * 118, x = (n & 63) + lean * (y - 60) * 0.5f;
    const int length = 3 + (speed > 100) * 3;
    line(x, y, x - lean * length * 0.5f, y - length);
  }
  for (int i = 0; i < 5; ++i) { // ripples
    const float age = fraction(time * 0.9f + i * 0.37f);
    const uint32_t n = mix(i * 31 + uint32_t(time * 0.9f + i * 0.37f));
    const float x = n & 63, y = 112 + (n >> 6 & 11), r = age * 11;
    for (int a = 0; a < 20; ++a)
      if (age < 0.6f || a % 2)
        dot(x + r * cosf(a * Turn / 20), y + r * 0.35f * sinf(a * Turn / 20));
  }
  if (e.snareLevel > 0.25f) {
    float x = 8 + mix(e.snares) % 48;
    for (int y = 0; y < 104; y += 8) {
      const float to = x + int(mix(e.snares * 16 + y) % 13) - 6;
      line(x, y, to, y + 8);
      line(x + 1, y, to + 1, y + 8);
      if (mix(e.snares + y) % 4 == 0) // a branch
        line(to, y + 8, to + int(mix(y) % 21) - 10, y + 17);
      x = to;
    }
  }
}

// A sleepy town whose houses are the volume of each part.
void View::lofi(const Engine &e) {
  for (int i = 0; i < 18; ++i) { // dust in the lamplight
    const uint32_t n = mix(i + 5);
    const float drift = time * (2 + (n >> 12 & 3));
    dot(int((n & 63) + 5 * sinf(time * 0.5f + i) + lean * 12) & 63,
        8 + int(fraction(((n >> 6) % 80 - drift) / 80) * 80));
  }
  const float parts[8] = {e.chordLevel, e.kickLevel, e.bassLevel, e.leadLevel,
                          e.snareLevel, e.chordLevel, e.hatLevel, e.bassLevel};
  constexpr uint8_t base[8] = {22, 14, 27, 18, 30, 16, 25, 19};
  for (int i = 0; i < 8; ++i) {
    const int left = i * 8, top = Height - base[i] - int(parts[i] * 15);
    box(left, top, 8, Height - top, Black);
    line(left, top, left + 7, top);
    line(left, top, left, Height);
    if (i % 3 == 0)
      line(left + 5, top - 4, left + 5, top);
    for (int y = top + 3; y < Height - 1; y += 5)
      for (int x = 0; x < 2; ++x)
        if (mix((y - top) * 8 + i * 97 + x + e.step / 8 * 13) % 3)
          box(left + 2 + x * 3, y, 2, 3);
  }
}

// Invaders march on the beat, and every lead note is a shot from the ship.
void View::arcade(const Engine &e) {
  constexpr char Arms[2][89] = {
      "..#.....#.....#...#.....#######...##.###.##.############.#######.##.#.....#.#...##.##...",
      "..#.....#..#..#...#..#.#.#######.####.###.#############.#########..#.....#..#.......#."};
  const int marched = e.step / 2 % 8, shift = marched < 4 ? marched * 3 : (8 - marched) * 3;
  const int pose = e.step / 4 % 2;
  for (int row = 0; row < 4; ++row) {
    const int y = (row < 2 ? 10 + row * 11 : 68 + row * 11) - (e.kickLevel > 0.5f ? 2 : 0);
    for (int i = 0; i < 4; ++i)
      sprite(i * 14 + (row % 2 ? 10 - shift : shift - 1), y, 11, Arms[(pose + row) % 2]);
  }
  const int ship = MidX + int(e.controls.across * 26);
  box(ship - 5, 118, 11, 3);
  box(ship - 1, 115, 3, 3);
  dot(ship, 114);
}

// The cone of a very large speaker.
void View::dubstep(const Engine &e) {
  const float push = 9 * e.wobble * e.bassLevel + 5 * e.kickLevel;
  for (int y = 0; y < Height; ++y) {
    const int dy = y > MidY ? y - MidY : MidY - y;
    for (int x = 0; x < Width; ++x) {
      const int dx = x > MidX ? x - MidX : MidX - x;
      // Close enough to the real distance, and far quicker.
      const int far = dx > dy ? dx + dy * 3 / 8 : dy + dx * 3 / 8;
      const int ridge = int(far * 2 - push * 2 + 64) % 22;
      shade(x, y, ridge < 11 ? ridge - 1 : (21 - ridge) / 3);
    }
  }
}

// ---- Parts every world shares ----

// The pattern as a ring: blocks for kicks, crosses for snares, specks for hats.
void View::sequence(const Engine &e) {
  const uint16_t *drums = e.rows();
  for (int s = 0; s < Bar; ++s) {
    const float a = Turn * s / Bar, x = MidX + StepRing * sinf(a), y = MidY - StepRing * cosf(a);
    const int px = int(x + 0.5f), py = int(y + 0.5f);
    const bool now = s == e.step % Bar;
    if (now) {
      box(px - 3, py - 3, 7, 7, Black);
      box(px - 2, py - 2, 5, 5);
      continue;
    }
    if (drums[KickRow] >> s & 1) {
      box(px - 2, py - 2, 5, 5, Black);
      box(px - 1, py - 1, 3, 3);
    } else if (drums[SnareRow] >> s & 1) {
      box(px - 2, py - 2, 5, 5, Black);
      box(px - 1, py, 3, 1);
      box(px, py - 1, 1, 3);
    } else if ((drums[HatRow] | drums[OpenRow] | drums[RollRow]) >> s & 1) {
      box(px - 1, py - 1, 3, 3, Black);
      dot(px, py);
    }
  }
  for (int i = 0; i < LoopSteps; ++i) {
    if (e.loop[i] < 0)
      continue;
    const float a = Turn * i / LoopSteps;
    const bool now = i == e.step % LoopSteps;
    const int px = MidX + LoopRing * sinf(a) + 0.5f, py = MidY - LoopRing * cosf(a) + 0.5f;
    box(px - now, py - now, 2 + now, 2 + now);
  }
}

// The sound itself, bent into a circle.
void View::orb(const Engine &e) {
  constexpr int Points = 128;
  // Start where the wave rises through zero, so it holds still enough to see.
  int from = 0;
  while (from < 120 && !(e.scope[uint8_t(e.scopeAt + from)] < 0 &&
                         e.scope[uint8_t(e.scopeAt + from + 1)] >= 0))
    ++from;
  const bool wub = e.controls.wub || e.dropSteps;
  const int lobes = 3 + e.wubRate;
  const float shake = e.build > 0.5f ? (mix(uint32_t(time * 50)) % 5 - 2.0f) * e.build : 0;
  float size = 12 + 4.5f * e.kickLevel + 2 * e.bassLevel - 6 * e.build;
  if (e.breath)
    size = 2;
  // Brighter filters fill it with more light.
  const float light = 5 + 5 * e.controls.bright + 5 * e.kickLevel;
  float lastX = 0, lastY = 0;
  for (int pass = 0; pass < 2; ++pass) {
    for (int i = 0; i <= Points; ++i) {
      const int at = i % Points;
      float wave = e.scope[uint8_t(e.scopeAt + from + at)] / 127.0f;
      if (at > Points - 24) { // meet the beginning again
        const float part = (Points - at) / 24.0f;
        wave = wave * part + e.scope[uint8_t(e.scopeAt + from)] / 127.0f * (1 - part);
      }
      const float a = Turn * i / Points, sx = sinf(a), cy = -cosf(a);
      float r = size + 7 * wave * (e.breath ? 0 : 1);
      if (wub)
        r += 4 * e.wobble * cosf(lobes * a + spin * 2);
      r = clamp(r, 1, 23);
      if (pass == 0) {
        for (int d = 0; d < r; ++d)
          shade(int(MidX + shake + sx * d + 0.5f), int(MidY + cy * d + 0.5f),
                int(light * (d / r) * (d / r) * 1.4f));
        continue;
      }
      const float x = MidX + shake + sx * r, y = MidY + cy * r;
      if (i)
        line(lastX, lastY, x, y);
      lastX = x;
      lastY = y;
    }
  }
}

// Where the hand is: the note a tilt picks, or the speed of the wobble.
void View::keys(const Engine &e) {
  box(0, 0, Width, 7, Black);
  if (e.controls.wub && !e.controls.lead) {
    for (int i = 0; i < WubRates; ++i)
      box(1 + i * 13, i == e.wubRate ? 0 : 2, 10, i == e.wubRate ? 6 : 1);
    return;
  }
  for (int i = 0; i < Degrees; ++i) {
    const bool here = i == e.degree, sounding = i == e.lastNote % Degrees && e.leadLevel > 0.2f;
    const int x = i * 5;
    if (here)
      box(x, 0, 4, 6);
    else
      box(x, sounding ? 1 : 3, 4, sounding ? 4 : 1);
  }
}

void View::draw(uint8_t *buffer, const Engine &e, uint32_t ms) {
  frame = buffer;
  const float dt = fminf(ms, 100) * 0.001f;
  time += dt;
  spin += dt * (0.5f + 3 * e.build + (e.dropSteps ? 1.5f : 0));
  lean += (clamp(e.controls.across, -1, 1) - lean) * fminf(1, dt * 9);

  if (!e.breath) { // before a drop, everything goes dark
    switch (e.vibe) {
      case 0: neon(e); break;
      case 1: acid(e); break;
      case 2: midnight(e); break;
      case 3: lofi(e); break;
      case 4: arcade(e); break;
      default: dubstep(e); break;
    }
  }

  // New since the last picture
  if (e.notes != notes) {
    Spark &s = sparks[nextSpark++ % 14];
    if (e.vibe == 4) {
      s = {MidX + clamp(e.controls.across, -1, 1) * 26, 112, 0, -150, 0.75f};
    } else {
      const float a = (e.lastNote / 9.0f - 1) * 2;
      s = {MidX + 14 * sinf(a), MidY - 14 * cosf(a), 62 * sinf(a), -62 * cosf(a), 1};
    }
  }
  if (e.snares != snares && e.snareLevel > 0.3f)
    waves[nextWave++ % 3] = 15;
  if (e.drops != drops || (e.dropSteps && e.kicks != kicks))
    flips[nextFlip++ % 3] = 1;
  notes = e.notes;
  snares = e.snares;
  drops = e.drops;
  kicks = e.kicks;

  for (float &r : waves) {
    if (r <= 0)
      continue;
    for (int i = 0; i < 48; ++i) // dashed, and sparser as it grows
      if (i % 4 < (r < 34 ? 3 : 1))
        dot(MidX + r * sinf(i * Turn / 48 + spin), MidY - r * cosf(i * Turn / 48 + spin));
    r += dt * 110;
    if (r > 75)
      r = 0;
  }
  for (Spark &s : sparks) {
    if (s.life <= 0)
      continue;
    line(s.x, s.y, s.x - s.vx * 0.09f, s.y - s.vy * 0.09f);
    box(int(s.x) - 1, int(s.y) - 1, 3, 3);
    s.x += s.vx * dt;
    s.y += s.vy * dt;
    s.life -= dt;
  }
  if (e.build > 0) { // streaks fall into the middle, faster and thicker
    const int count = 6 + int(34 * e.build);
    for (int i = 0; i < count; ++i) {
      const uint32_t n = mix(i * 7 + 3);
      const float a = (n & 1023) * Turn / 1024;
      const float in = 1 - fraction(time * (0.8f + 1.8f * e.build) + (n >> 10 & 255) / 256.0f);
      const float r = 14 + 62 * in, longer = r + 3 + 12 * e.build;
      line(MidX + r * sinf(a), MidY - r * cosf(a), MidX + longer * sinf(a), MidY - longer * cosf(a));
    }
  }
  if (!e.breath)
    sequence(e);
  orb(e);
  if (!e.breath)
    keys(e);

  for (float &r : flips) {
    if (r <= 0)
      continue;
    flipRing(r - 26, r);
    r += dt * 190;
    if (r > 115)
      r = 0;
  }
  if (e.build > 0.8f && e.step % 2 == 0) // strobe
    for (int i = 0; i < 1024; ++i)
      buffer[i] ^= 0xFF;
}

void View::drawEditor(uint8_t *buffer, const Engine &e, int row, int at, uint32_t ms) {
  frame = buffer;
  constexpr int CenterY = 36;
  const float dt = fminf(ms, 100) * 0.001f, soon = fminf(1, dt * 14);
  time += dt;
  const int now = e.step % Bar;

  // A hand sweeps around with the song and leaves a fading trail.
  const float hand = Turn * (now + e.within) / Bar;
  for (int i = 20; i >= 0; --i) {
    const float a = hand - i * 0.045f, sx = sinf(a), cy = -cosf(a);
    for (int r = 4; r < 33; ++r) {
      const int x = int(MidX + r * sx + 0.5f), y = int(CenterY + r * cy + 0.5f);
      if (!i || 7 - i / 3 > Pattern[y & 3][x & 3])
        dot(x, y);
    }
  }
  const float beatSize = 2 + 2.5f * e.kickLevel;
  for (int y = -5; y <= 5; ++y)
    for (int x = -5; x <= 5; ++x)
      if (x * x + y * y <= beatSize * beatSize)
        dot(MidX + x, CenterY + y);

  // The chosen drum swings out to the big ring, and the others move inward.
  for (int r = 0, inner = 0; r < RowCount; ++r) {
    const float home = r == row ? 27.5f : 20 - 4 * inner++;
    radius[r] += (home - radius[r]) * soon;
    for (int s = 0; s < Bar; ++s) {
      const bool hit = e.own[r] >> s & 1, playing = hit && s == now;
      const float a = Turn * s / Bar;
      const int x = int(MidX + radius[r] * sinf(a) + 0.5f);
      const int y = int(CenterY - radius[r] * cosf(a) + 0.5f);
      if (r != row) {
        if (hit)
          box(x - playing, y - playing, 2 + playing, 2 + playing);
        continue;
      }
      const int half = playing ? 3 : hit ? 2 : s % 4 ? 0 : 1; // beats are easier to find
      box(x - half - 1, y - half - 1, 2 * half + 3, 2 * half + 3, Black);
      box(x - half, y - half, 2 * half + 1, 2 * half + 1);
      if (half == 1)
        dot(x, y, Black);
    }
  }
  // Four corners frame the step, taking the short way around.
  float away = Turn * at / Bar - cursor;
  away -= Turn * floorf(away / Turn + 0.5f);
  cursor += away * fminf(1, dt * 22);
  const int x = int(MidX + 27.5f * sinf(cursor) + 0.5f);
  const int y = int(CenterY - 27.5f * cosf(cursor) + 0.5f);
  for (int i = 0; i < 4; ++i) {
    const int sx = i % 2 ? 1 : -1, sy = i / 2 ? 1 : -1;
    for (int n = 0; n < 3; ++n) {
      dot(x + sx * (4 - n), y + sy * 4);
      dot(x + sx * 4, y + sy * (4 - n));
    }
  }
  box(0, NameTop, Width, EditorBottom - NameTop, Black);

  // The whole beat at a glance: a line per drum, with the song running through.
  constexpr int Top = NameBottom + 2;
  for (int r = 0; r < RowCount; ++r)
    for (int s = 0; s < Bar; ++s) {
      if (e.own[r] >> s & 1)
        box(s * 4, Top + r * 3, 3, 2);
      else if (r == row)
        dot(s * 4 + 1, Top + r * 3);
    }
  box(now * 4, Top - 1, 3, RowCount * 3, Flip);
  box(at * 4, Top + RowCount * 3, 3, 1);
}

void drawTitle(uint8_t *buffer, uint32_t ms, int bottom) {
  frame = buffer;
  const float t = ms * 0.001f;
  for (int layer = 0; layer < 3; ++layer) {
    int last = 0;
    for (int x = 0; x < Width; ++x) {
      const float swell = 0.6f + 0.4f * sinf(t * 1.3f + layer);
      const float y = bottom * 0.5f * (1 + 0.95f * swell * sinf(x * (0.09f + 0.045f * layer) + t * (2 + layer)));
      const int now = int(clamp(y, 0, bottom - 1));
      if (x)
        line(x - 1, last, x, now);
      last = now;
    }
  }
}
}
