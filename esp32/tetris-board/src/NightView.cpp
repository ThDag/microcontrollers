#include "NightView.h"

namespace Lighthouse {
namespace {
constexpr int Width = 64, Height = 128;
constexpr float Focal = 50;      // pixels, about 65 degrees across
constexpr float EyeHeight = 1.9f; // meters above the water
constexpr float NearPlane = 0.25f;
constexpr float LanternHeight = 15;
constexpr float LampUp = 1.0f, LampAhead = 1.6f; // on the bow of the boat

// ---- Pixels ----
// Brightness runs from 0 to 64. A fixed pattern of thresholds turns it into
// black and white, so still surfaces stay still and few bytes change.

constexpr uint8_t Pattern[8][8] = {
    {0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
    {3, 35, 11, 43, 1, 33, 9, 41},  {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};

uint8_t *frame;
int rows; // drawing stops above this row

inline bool inside(int x, int y) {
  return unsigned(x) < unsigned(Width) && unsigned(y) < unsigned(rows);
}
// The panel is mounted sideways: a screen column is a run of bytes.
inline uint8_t *column(int x) { return frame + (63 - x) / 8 * 128; }
inline uint8_t bitOf(int x) { return 1 << ((63 - x) & 7); }

inline void set(uint8_t &byte, uint8_t bit, bool on) { byte = on ? byte | bit : byte & ~bit; }
void dot(int x, int y, bool on = true) {
  if (inside(x, y))
    set(column(x)[y], bitOf(x), on);
}
// Opaque and additive dithered pixels.
void shade(int x, int y, int level) { dot(x, y, level > Pattern[y & 7][x & 7]); }
void glow(int x, int y, int level) {
  if (level > Pattern[y & 7][x & 7])
    dot(x, y);
}

// An opaque dithered run of pixels, including both ends.
void span(int from, int to, int y, int level) {
  if (unsigned(y) >= unsigned(rows))
    return;
  const uint8_t *pattern = Pattern[y & 7];
  if (to >= Width)
    to = Width - 1;
  for (int x = from < 0 ? 0 : from; x <= to; ++x)
    set(column(x)[y], bitOf(x), level > pattern[x & 7]);
}

int8_t sines[256];
constexpr int StarCount = 90;
struct { float bearing, height; } stars[StarCount];
void makeTables();
inline float wavy(float turns) { // a cheap sine, with a period of 1
  return sines[int(floorf(turns * 256)) & 255] / 127.0f;
}
// Repeatable scatter for details that need no state.
inline uint32_t mix(uint32_t n) {
  n = (n ^ 61) ^ (n >> 16);
  n *= 9;
  n ^= n >> 4;
  n *= 0x27d4eb2d;
  return n ^ (n >> 15);
}
inline float part(uint32_t n) { return (mix(n) & 1023) / 1023.0f; }
float clamp(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

void makeTables() {
  if (sines[64])
    return;
  for (int i = 0; i < 256; ++i)
    sines[i] = lroundf(127 * sinf(i * Pi / 128));
  for (int i = 0; i < StarCount; ++i)
    stars[i] = {part(i * 3) * 2 * Pi - Pi, 4 + 62 * part(i * 3 + 1)};
}

// ---- Camera and light ----

struct Point3 { float x, y, z; }; // right, up and ahead of the viewer, meters
struct Shade { int plain, lamp; };  // brightness on its own, and added by the lamp

struct {
  Vec at, ahead, right;
  float height, horizon, roll;
  float yaw, lampYaw, reach, power;
  float day, flash, sun; // sun: the bearing it rises at
  bool lightning, fog;
  int homely; // light that the tower sheds on its own rocks
  uint32_t ms;
  // The lit cone on each row: its middle in 1/16 pixels, how quickly it ends
  // to the sides, and its strength from 0 to 64.
  int middle[Height], narrow[Height], strength[Height];
  int8_t first[Height], last[Height]; // columns it can reach, none if first > last
} eye;
uint8_t coneEdge[65]; // from the middle of the cone to its side

Point3 seen(Vec place, float height) {
  const Vec to = place - eye.at;
  return {dot(to, eye.right), height - eye.height, dot(to, eye.ahead)};
}
inline float screenX(const Point3 &p) { return 32 + Focal * p.x / p.z; }
inline float screenY(const Point3 &p) {
  return eye.horizon - Focal * p.y / p.z + eye.roll * Focal * p.x / p.z;
}
inline float horizonAt(int x) { return eye.horizon + eye.roll * (x - 32); }

// Full strength nearby, falling away quickly near the end of the lamp's reach.
float lampAt(float far) {
  const float part = far / eye.reach;
  return part >= 1 ? 0 : eye.power * (1 - part * part);
}
inline int lampOn(int x, int y) {
  const int off = x * 16 - eye.middle[y];
  const int part = (off < 0 ? -off : off) * eye.narrow[y] >> 12;
  return part > 63 ? 0 : coneEdge[part] * eye.strength[y] >> 6;
}
int lampOnPoint(float x, float y) {
  const int row = lroundf(y);
  return x < -40 || x > 104 ? 0 : lampOn(lroundf(x), row < 0 ? 0 : row >= Height ? Height - 1 : row);
}

void lookFrom(Vec at, float height, float yaw, float horizon, float roll) {
  makeTables();
  eye.at = at;
  eye.height = height;
  eye.yaw = yaw;
  eye.ahead = toward(yaw);
  eye.right = {eye.ahead.z, -eye.ahead.x};
  eye.horizon = horizon;
  eye.roll = roll;
}

// `lamp` is where the light stands, as seen by the viewer.
void aimLamp(float yaw, float reach, float power, Point3 lamp) {
  eye.lampYaw = yaw;
  eye.reach = reach;
  eye.power = power;
  for (int i = 0; i < 65; ++i) {
    const float edge = clamp((1 - i / 64.0f) / 0.38f, 0, 1);
    coneEdge[i] = 64 * edge * edge * (3 - 2 * edge);
  }
  constexpr float Spread = Focal * 0.29f, Top = 0.66f;
  const float aim = 32 + Focal * tanf(clamp(wrap(yaw - eye.yaw), -1.2f, 1.2f));
  const float from = lamp.z > 0.1f ? screenX(lamp) : aim, near = fmaxf(lamp.z, 0.1f);
  for (int y = 0; y < Height; ++y) {
    const float up = (eye.horizon - y) / Focal;
    // On the water the cone starts at the lamp and widens toward the horizon.
    float out = 1, round = 1;
    if (up < 0)
      out = 1 - near * -up / eye.height;
    else
      round = sqrtf(fmaxf(0, 1 - up * up / (Top * Top)));
    if (out <= 0 || round <= 0.05f) {
      eye.strength[y] = eye.narrow[y] = eye.middle[y] = 0;
      eye.first[y] = Width;
      eye.last[y] = -1;
      continue;
    }
    const float middle = from + (aim - from) * out, half = 1.5f + Spread * out * round;
    eye.middle[y] = middle * 16;
    eye.narrow[y] = 64 * 4096 / (16 * half);
    eye.first[y] = clamp(middle - half, 0, Width);
    eye.last[y] = clamp(middle + half + 1, -1, Width - 1);
    eye.strength[y] = 64 * clamp(up > 0 ? (Top - up) / 0.4f : 1, 0, 1);
  }
}

// ---- Shapes ----

// A filled convex shape, cut off where it passes behind the viewer.
void polygon(const Point3 *in, int count, Shade s) {
  float px[8], py[8];
  int n = 0;
  for (int i = 0; i < count; ++i) {
    const Point3 &a = in[i], &b = in[(i + 1) % count];
    if (a.z >= NearPlane) {
      px[n] = screenX(a);
      py[n++] = screenY(a);
    }
    if ((a.z >= NearPlane) != (b.z >= NearPlane)) {
      const float t = (NearPlane - a.z) / (b.z - a.z);
      const Point3 cut = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, NearPlane};
      px[n] = screenX(cut);
      py[n++] = screenY(cut);
    }
  }
  if (n < 3)
    return;
  float left = px[0], right = px[0];
  for (int i = 1; i < n; ++i) {
    left = fminf(left, px[i]);
    right = fmaxf(right, px[i]);
  }
  const int first = left < 0 ? 0 : int(ceilf(left - 0.5f));
  const int last = right > Width ? Width - 1 : int(ceilf(right - 0.5f)) - 1;
  for (int x = first; x <= last; ++x) {
    const float middle = x + 0.5f;
    float top = 1e6f, bottom = -1e6f;
    for (int i = 0; i < n; ++i) {
      const int j = i + 1 == n ? 0 : i + 1;
      if ((px[i] <= middle) == (px[j] <= middle))
        continue;
      const float y = py[i] + (py[j] - py[i]) * (middle - px[i]) / (px[j] - px[i]);
      top = fminf(top, y);
      bottom = fmaxf(bottom, y);
    }
    if (top > bottom)
      continue;
    const int from = top < 0 ? 0 : int(ceilf(top - 0.5f));
    const int to = bottom > rows ? rows - 1 : int(ceilf(bottom - 0.5f)) - 1;
    uint8_t *bytes = column(x);
    const uint8_t bit = bitOf(x);
    for (int y = from; y <= to; ++y)
      set(bytes[y], bit, s.plain + (s.lamp * lampOn(x, y) >> 6) > Pattern[y & 7][x & 7]);
  }
}

void line(float x0, float y0, float x1, float y1, int level = 64) {
  const float dx = x1 - x0, dy = y1 - y0;
  int steps = ceilf(fmaxf(fabsf(dx), fabsf(dy)));
  if (steps > 400)
    return;
  for (int i = 0; i <= steps; ++i) {
    const float t = steps ? float(i) / steps : 0;
    if (level)
      glow(lroundf(x0 + dx * t), lroundf(y0 + dy * t), level);
    else
      dot(lroundf(x0 + dx * t), lroundf(y0 + dy * t), false);
  }
}
void line3(Point3 a, Point3 b, int level = 64) {
  if (a.z < NearPlane && b.z < NearPlane)
    return;
  if (a.z < NearPlane || b.z < NearPlane) {
    Point3 &behind = a.z < b.z ? a : b;
    const Point3 &front = a.z < b.z ? b : a;
    const float t = (NearPlane - behind.z) / (front.z - behind.z);
    behind = {behind.x + (front.x - behind.x) * t, behind.y + (front.y - behind.y) * t, NearPlane};
  }
  line(screenX(a), screenY(a), screenX(b), screenY(b), level);
}
// The edge between two lit faces.
void ridge(const Point3 &a, const Point3 &b, Shade s) {
  if (a.z < NearPlane || b.z < NearPlane)
    return;
  const float x0 = screenX(a), y0 = screenY(a), dx = screenX(b) - x0, dy = screenY(b) - y0;
  const int steps = ceilf(fmaxf(fabsf(dx), fabsf(dy)));
  for (int i = 0; i <= steps && steps < 300; ++i) {
    const int x = lroundf(x0 + dx * i / fmaxf(steps, 1)), y = lroundf(y0 + dy * i / fmaxf(steps, 1));
    if (inside(x, y))
      glow(x, y, s.plain + (s.lamp * lampOn(x, y) >> 6));
  }
}
void disc(float cx, float cy, float r, int level) {
  const float reach = r * r + 0.3f;
  const int last = floorf(cy + r + 0.3f);
  for (int y = ceilf(cy - r - 0.3f); y <= last; ++y) {
    const float room = reach - (y - cy) * (y - cy);
    if (room < 0)
      continue;
    const float half = sqrtf(room);
    span(ceilf(cx - half), floorf(cx + half), y, level);
  }
}
void box(float x0, float y0, float x1, float y1, int level) {
  const int from = lroundf(x0), to = lroundf(x1), last = lroundf(y1);
  for (int y = lroundf(y0); y <= last; ++y)
    span(from, to, y, level);
}
void bar(float x0, float y0, float x1, float y1, float thick, int level) {
  const int steps = ceilf(fmaxf(fabsf(x1 - x0), fabsf(y1 - y0)) / fmaxf(1, thick * 0.6f));
  for (int i = 0; i <= steps; ++i) {
    const float t = steps ? float(i) / steps : 0;
    disc(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, thick * 0.5f, level);
  }
}

// ---- Sky and sea ----

void drawSky() {
  if (!eye.fog) {
    const float shown = 1 - fmaxf(eye.day, eye.lightning ? eye.flash : 0);
    for (int i = 0; i < StarCount && shown > 0.3f; ++i) {
      const float across = wrap(stars[i].bearing - eye.yaw);
      if (fabsf(across) > 0.7f)
        continue;
      const float x = 32 + Focal * tanf(across), y = horizonAt(x) - stars[i].height;
      if ((eye.ms / 180 + i * 7) % 23 && part(i) < shown * 1.2f)
        dot(lroundf(x), lroundf(y));
    }
  }
  const int bolt = eye.lightning ? eye.flash * eye.flash * 46 : eye.flash * 5;
  for (int x = 0; x < Width; ++x) {
    const int horizon = lroundf(horizonAt(x));
    const int from = eye.day > 0 ? 0 : horizon - (bolt * 6 > 9 ? bolt * 6 : 9);
    for (int y = from < 0 ? 0 : from; y < horizon && y < rows; ++y) {
      const int up = horizon - y;
      int level = up < 9 ? 5 - up / 2 : 0; // a trace of light behind the rocks
      level += bolt - up / 6;
      if (eye.day > 0)
        level += eye.day * (66 - up * 0.75f);
      glow(x, y, level);
    }
  }
}

// Phases are in 1/256 of a wave, with 8 more bits of fraction.
struct Ripple { float x, z, speed; };
constexpr int RippleCount = 5; // the last two are only for water close by
constexpr Ripple Ripples[RippleCount] = {
    {0.9f, 0.5f, 1.0f}, {-0.8f, 1.5f, 1.5f}, {2.6f, 1.1f, 2.3f}, {-5.2f, 7.1f, 3.4f}, {9.4f, 4.9f, 4.3f}};
constexpr float ToPhase = 256 * 256 / (2 * Pi);

void drawSea(const Game *game) {
  int phase[RippleCount];
  for (int i = 0; i < RippleCount; ++i) {
    const Ripple &r = Ripples[i];
    phase[i] = int32_t(fmodf(r.x * eye.at.x + r.z * eye.at.z + r.speed * eye.ms * 0.001f, 2 * Pi) *
                       ToPhase);
  }
  const bool sweeping = !game || game->towerLit();
  const Vec beam = toward(game ? game->tower : eye.ms * 0.0007f);
  const float behind = dot(eye.at, beam), aside = eye.at.x * beam.z - eye.at.z * beam.x;
  const int haze = eye.fog ? 9 : 0;
  const int bright = eye.lightning ? eye.flash * eye.flash * 26 : eye.flash * eye.flash * 34;

  for (int x = 0; x < Width; ++x) {
    const float across = (x - 31.5f) / Focal;
    const Vec ray = eye.ahead + eye.right * across;
    int slope[RippleCount];
    for (int i = 0; i < RippleCount; ++i)
      slope[i] = (Ripples[i].x * ray.x + Ripples[i].z * ray.z) * ToPhase / 16;
    // Where along this column the tower's beam lies on the water: a wedge, so
    // each of its limits is a straight line in the distance d.
    const float alongRay = dot(ray, beam), asideRay = ray.x * beam.z - ray.z * beam.x;
    float nearest = 0, farthest = sweeping ? 95 : -1;
    auto limit = [&](float slope, float most) { // slope * d < most
      if (slope > 0)
        farthest = fminf(farthest, most / slope);
      else if (slope < 0)
        nearest = fmaxf(nearest, most / slope);
      else if (most <= 0)
        farthest = -1;
    };
    const float wide = 0.7f + behind * 0.05f;
    limit(asideRay - 0.05f * alongRay, wide - aside);
    limit(-asideRay - 0.05f * alongRay, wide + aside);
    limit(-alongRay, behind - 5);
    limit(alongRay, 95 - behind);
    const float slant = sqrtf(1 + across * across);
    const float sun = fabsf(across - tanf(clamp(wrap(eye.sun - eye.yaw), -1.3f, 1.3f)));
    const float horizon = horizonAt(x);
    uint8_t *bytes = column(x);
    const uint8_t bit = bitOf(x);
    int from = int(ceilf(horizon));
    int sweptFrom = Height, sweptTo = -1;
    if (nearest < farthest) {
      const float scale = eye.height * Focal, start = horizon - 0.5f;
      sweptFrom = ceilf(start + scale / farthest);
      sweptTo = nearest < 1 ? Height : int(start + scale / nearest);
    }
    const bool everywhere = bright || eye.day > 0;
    for (int y = from < 0 ? 0 : from; y < rows; ++y) {
      const bool swept = y >= sweptFrom && y <= sweptTo;
      const int lit = x >= eye.first[y] && x <= eye.last[y] ? lampOn(x, y) : 0;
      if (!lit && !swept && !everywhere)
        continue; // most of the sea, and already black
      const float depth = eye.height * Focal / (y - horizon + 0.5f);
      const int d = depth > 200 ? 3200 : int(depth * 16);
      auto wave = [&](int i) { return sines[((phase[i] + d * slope[i]) >> 8) & 255]; };
      // Long waves far away, blending into small ones near the boat.
      const int fine = depth > 9 ? 0 : depth < 4 ? 64 : int((9 - depth) * 12.8f);
      int crest = wave(2);
      if (fine < 64)
        crest += (wave(0) + wave(1)) * (64 - fine) >> 6;
      if (fine)
        crest += (wave(3) + wave(4)) * fine >> 6;
      // Mostly dark water with thin bright crests, which is what makes it look wet.
      const int wet = crest > 165 ? 58 : crest > 105 ? 27 : crest > 0 ? 9 : 4;
      int level = 0;
      if (lit) {
        const float far = depth * slant;
        level = int(lampAt(far) * clamp(depth * 0.5f - 1.1f, 0.15f, 1) * lit) * wet >> 6;
        level += haze * lit >> 6;
      }
      if (swept)
        level += int(46 - (behind + depth * alongRay) * 0.35f) * wet >> 6;
      if (bright)
        level += bright * wet >> 6;
      if (eye.day > 0) {
        const float glitter = sun < 0.16f && crest > -60 ? 1.6f : clamp(depth / 30, 0, 1);
        level += eye.day * (crest > 105 ? 22 : 40 + 16 * glitter);
      }
      set(bytes[y], bit, level > Pattern[y & 7][x & 7]);
    }
  }

  // Starlight on the water, fixed in place, so movement shows in the dark.
  constexpr float Tile = 26;
  for (int i = 0; i < 70; ++i) {
    if ((eye.ms / 140 + i * 5) % 9 > 3)
      continue;
    Vec at = {part(i * 2 + 400) * Tile - eye.at.x, part(i * 2 + 401) * Tile - eye.at.z};
    at = {at.x - Tile * floorf(at.x / Tile + 0.5f), at.z - Tile * floorf(at.z / Tile + 0.5f)};
    const Point3 p = {dot(at, eye.right), -eye.height, dot(at, eye.ahead)};
    if (p.z > 1)
      dot(lroundf(screenX(p)), lroundf(screenY(p)));
  }
}

// ---- Things in the sea ----

// How bright an upright object is, for shapes drawn as flat figures.
int brightness(const Point3 &p, float x, float y) {
  const float far = sqrtf(p.x * p.x + p.z * p.z);
  const float level = lampAt(far) * lampOnPoint(x, y) * 1.3f + eye.flash * eye.flash * 60 +
                      eye.day * 60;
  return level > 64 ? 64 : level;
}

void foam(Vec at, float radius, uint32_t seed, float nearest) {
  // Surf shows faintly even in the dark, but only close by.
  const float far = length(at - eye.at) - radius;
  const float light = lampAt(far) * 64;
  for (int i = 0; i < 16; ++i) {
    const float angle = (i + part(seed + i)) * (2 * Pi / 16);
    const float wash = 1.05f + 0.12f * wavy(eye.ms * 0.0004f + part(seed + i + 40));
    const Point3 p = seen(at + toward(angle) * (radius * wash), 0.05f);
    if (p.z < 0.5f)
      continue;
    const int x = lroundf(screenX(p)), y = lroundf(screenY(p));
    if (!inside(x, y))
      continue;
    const bool faint = far < nearest && (eye.ms / 160 + i * 3) % 7 < 2;
    if (faint || light * lampOn(x, y) > 900 || eye.flash > 0.4f || eye.day > 0.3f) {
      dot(x, y);
      if (p.z < 9)
        dot(x + 1, y);
    }
  }
}

void drawRock(const Rock &rock) {
  constexpr int Sides = 6;
  const uint32_t seed = rock.shape * 31;
  Point3 base[Sides], waist[Sides];
  Vec baseAt[Sides], waistAt[Sides];
  const float waistHeight = rock.height * (0.45f + 0.2f * part(seed));
  for (int i = 0; i < Sides; ++i) {
    const float angle = (i + 0.6f * part(seed + i + 1)) * (2 * Pi / Sides) + rock.shape;
    const Vec out = toward(angle);
    baseAt[i] = rock.at + out * (rock.radius * (0.92f + 0.2f * part(seed + i + 9)));
    waistAt[i] = rock.at + out * (rock.radius * (0.5f + 0.32f * part(seed + i + 17)));
    base[i] = seen(baseAt[i], -0.2f);
    waist[i] = seen(waistAt[i], waistHeight * (0.8f + 0.4f * part(seed + i + 25)));
  }
  const Vec tipAt = rock.at + toward(rock.shape * 2) * (rock.radius * 0.25f);
  const Point3 tip = seen(tipAt, rock.height);

  // Light from the tower, or from the sky behind it by day and in a storm.
  const Vec inward = rock.at * (-1 / fmaxf(length(rock.at), 1));
  const float swept = eye.flash * eye.flash;
  auto face = [&](const Point3 *corners, int count, Vec a, Vec b, float rise) {
    // The outward normal, from the edge direction seen from above.
    Vec out = {-(b.z - a.z), b.x - a.x};
    if (dot(out, (a + b) * 0.5f - rock.at) < 0)
      out = out * -1;
    const float size = 1 / fmaxf(length(out), 0.01f);
    out = out * size;
    const Vec middle = (a + b) * 0.5f, back = eye.at - middle;
    const float far = fmaxf(length(back), 0.1f);
    const float facing = dot(out, back) / far;
    // Hidden sides need no drawing. Tilted tops can be seen a little further round.
    if (facing < -0.25f - rise * 0.5f)
      return;
    const float grain = 0.62f + 0.5f * part(seed + int(size * 977));
    const float lamp = lampAt(far) * (0.1f + 0.85f * fmaxf(0, facing) * fmaxf(0, facing)) * grain;
    float plain = 0;
    if (eye.lightning)
      plain = swept * 5;
    else
      plain = swept * 58 * (0.12f + 0.88f * fmaxf(0, dot(out, inward))) * grain;
    plain += eye.day * 30 * fmaxf(0, out.x * 0.8f - out.z * 0.6f) * grain;
    plain += eye.homely * (0.3f + fmaxf(0, facing));
    polygon(corners, count, {int(plain), int(fminf(lamp, 1) * 64)});
    if (far > 22 || eye.day > 0.5f)
      return;
    const Shade edge = {int(plain * 1.4f), int(lampAt(far) * 78)};
    ridge(corners[0], corners[count - 1], edge);
    ridge(corners[1], corners[2], edge);
    if (count == 4)
      ridge(corners[2], corners[3], {edge.plain / 2, edge.lamp / 2});
  };
  // Far sides first, so near ones cover them.
  int order[Sides];
  for (int i = 0; i < Sides; ++i) {
    const float z = base[i].z + base[(i + 1) % Sides].z;
    int j = i;
    for (; j > 0 && base[order[j - 1]].z + base[(order[j - 1] + 1) % Sides].z < z; --j)
      order[j] = order[j - 1];
    order[j] = i;
  }
  for (int i : order) {
    const int j = (i + 1) % Sides;
    const Point3 top[] = {waist[i], waist[j], tip};
    face(top, 3, waistAt[i], waistAt[j], 1);
  }
  for (int i : order) {
    const int j = (i + 1) % Sides;
    const Point3 lower[] = {base[i], base[j], waist[j], waist[i]};
    face(lower, 4, baseAt[i], baseAt[j], 0.2f);
  }
  foam(rock.at, rock.radius, seed, 9);
}

// A person on a bit of wreck. `still` is what gives a false one away.
void drawFigure(Vec at, int who, bool waving, bool still, bool candle) {
  const float bob = 0.08f * wavy(eye.ms * 0.0005f + who * 0.17f);
  const Point3 p = seen(at, bob);
  if (p.z < 0.8f)
    return;
  const float s = 1.25f * Focal / p.z, x = screenX(p), y = screenY(p);
  const int light = brightness(p, x, y - s);
  if (candle)
    for (int i = 0; i < (s > 4 ? 5 : 1); ++i)
      dot(lroundf(x + 0.45f * s) + (i == 1) - (i == 2), lroundf(y - 1.0f * s) + (i == 3) - (i == 4));
  if (light < 8)
    return;
  const float feet = y - 0.2f * s, neck = feet - 0.95f * s;
  const bool animal = who == 2 || who == 14;
  const float hop = animal && waving ? 0.12f * s * fabsf(wavy(eye.ms * 0.0025f)) : 0;
  const float wag = 0.2f * s * wavy(eye.ms * 0.003f);
  const float swing = waving ? wavy(eye.ms * 0.0016f + who * 0.3f) : 0;
  const float lean = still ? 0.13f * s : 0; // its head hangs to one side
  for (int pass = 0; pass < 2; ++pass) { // a dark outline, then the shape
    const float grow = pass ? 0 : 1.2f;
    const int level = pass ? light : 0;
    box(x - 0.8f * s - grow, y - 0.12f * s - grow, x + 0.75f * s + grow, y + 0.02f * s + grow, level);
    box(x - 0.6f * s, y + 0.05f * s, x + 0.9f * s, y + 0.12f * s, level);
    if (animal) {
      disc(x - 0.15f * s, feet - 0.25f * s - hop, 0.28f * s + grow, level);
      disc(x + 0.24f * s, feet - 0.55f * s - hop, 0.23f * s + grow, level);
      for (float ear = 0.1f; ear < 0.5f; ear += 0.26f)
        bar(x + ear * s, feet - 0.95f * s - hop, x + ear * s, feet - 0.6f * s - hop, 1 + 2 * grow, level);
      bar(x - 0.38f * s, feet - 0.35f * s - hop, x - 0.55f * s + wag, feet - 0.8f * s - hop, 1 + 2 * grow, level);
      continue;
    }
    bar(x, feet, x, neck + 0.16f * s, 0.34f * s + 2 * grow, level);
    disc(x + lean, neck - 0.24f * s, 0.22f * s + grow, level);
    for (int side = -1; side <= 1; side += 2) {
      const float shoulderX = x + side * 0.2f * s, shoulderY = neck + 0.12f * s;
      const float handX = shoulderX + side * (waving ? 0.32f + 0.2f * swing * side : 0.1f) * s;
      const float handY = shoulderY + (waving ? -0.62f : 0.6f) * s;
      bar(shoulderX, shoulderY, handX, handY, fmaxf(1, 0.13f * s) + 2 * grow, level);
    }
  }
  if (animal || s < 9)
    return;
  for (int side = -1; side <= 1; side += 2)
    dot(lroundf(x + lean + side * 0.09f * s), lroundf(neck - 0.26f * s), false);
  if (still) // it smiles
    line(x + lean - 0.1f * s, neck - 0.13f * s, x + lean + 0.12f * s, neck - 0.16f * s, 0);
}

void drawBarrel(Vec at) {
  const Point3 p = seen(at, 0.06f * wavy(eye.ms * 0.0006f));
  if (p.z < 0.8f)
    return;
  const float s = 1.3f * Focal / p.z, x = screenX(p), y = screenY(p);
  const int light = brightness(p, x, y);
  if (light < 8)
    return;
  box(x - 0.42f * s - 1, y - 0.72f * s - 1, x + 0.42f * s + 1, y + 1, 0);
  box(x - 0.42f * s, y - 0.62f * s, x + 0.42f * s, y, light);
  box(x - 0.34f * s, y - 0.72f * s, x + 0.34f * s, y - 0.62f * s, light);
  line(x - 0.42f * s, y - 0.45f * s, x + 0.42f * s, y - 0.45f * s, 0);
  line(x - 0.42f * s, y - 0.12f * s, x + 0.42f * s, y - 0.12f * s, 0);
}

void teeth(float x, float y, float width, float height, int count, bool up, int level) {
  const float step = width / count;
  for (int i = 0; i < count; ++i) {
    const float left = x - width / 2 + i * step;
    for (float dx = 0; dx < step; ++dx) {
      const float tall = height * (1 - fabsf(2 * dx / step - 1));
      for (float dy = 0; dy < tall; ++dy)
        shade(lroundf(left + dx), lroundf(up ? y - dy : y + dy), level);
    }
  }
}

void drawLurker(const Lurker &l) {
  const float down = l.state == Lurker::Fleeing ? 1.4f - l.timer : 0;
  const Point3 p = seen(l.at, -down * 1.6f + 0.1f * wavy(eye.ms * 0.0007f));
  if (p.z < 0.9f || l.state == Lurker::Away)
    return;
  const float shiver = l.lit ? 0.09f * wavy(eye.ms * 0.012f) : 0;
  const float s = 1.4f * Focal / p.z, x = screenX(p) + shiver * s, y = screenY(p);
  const float water = screenY(seen(l.at, 0));
  const int light = brightness(p, x, y - s);
  auto clipped = [&](float cx, float cy, float r, int level) {
    for (int py = floorf(cy - r); py <= cy + r && py <= water; ++py) {
      const float room = r * r + 0.3f - (py - cy) * (py - cy);
      if (room >= 0)
        span(ceilf(cx - sqrtf(room)), floorf(cx + sqrtf(room)), py, level);
    }
  };
  // A back and a head, black against anything behind them.
  if (s > 2.5f) {
    clipped(x + 1.6f * s, y + 0.3f * s, 0.6f * s, light / 2);
    clipped(x, y - 0.5f * s, 1.02f * s + 1.5f, 0);
    clipped(x, y - 0.5f * s, 1.02f * s, light);
    clipped(x, y - 0.38f * s, 0.98f * s - 0.7f, light / 8);
  }
  const bool blink = !l.lit && (eye.ms + int(l.at.x * 100)) % 2900 < 130;
  const float open = l.lit ? 0.08f : 0.16f; // narrowed against the light
  if (!blink && down < 0.5f) {
    for (int side = -1; side <= 1; side += 2) {
      const float ex = x + side * 0.4f * s, ey = y - 0.72f * s;
      const int across = lroundf(fmaxf(0, 0.24f * s)), tall = lroundf(open * s);
      for (int dx = -across; dx <= across; ++dx) {
        const int slant = lroundf(side * dx * -0.5f);
        for (int dy = -tall; dy <= tall; ++dy)
          dot(lroundf(ex) + dx, lroundf(ey) + dy + slant);
      }
      if (s > 9)
        for (int dy = -tall; dy <= tall; ++dy)
          dot(lroundf(ex), lroundf(ey) + dy, false);
    }
  }
  if (s > 4 && down == 0 && (light > 20 || p.z < 5)) {
    teeth(x, y - 0.3f * s, 1.3f * s, 0.4f * s, 5, false, 64);
    teeth(x, y + 0.2f * s, 1.0f * s, 0.25f * s, 4, true, 64);
  }
}

// The false castaway's real shape: a mouth with a light on a stalk.
void drawAngler(const FalseLight &f) {
  const float t = 1 - f.timer / 1.6f;
  const float rise = t < 0.2f ? t * 5 : t > 0.7f ? 1 - (t - 0.7f) * 3.3f : 1;
  const Point3 p = seen(f.at, 0);
  if (p.z < 0.8f)
    return;
  const float s = 1.4f * Focal / p.z, x = screenX(p), y = screenY(p);
  const float up = 1.7f * s * rise;
  const int light = brightness(p, x, y - s) * 3 / 4 + 10;
  for (int py = lroundf(y - up) - 1; py <= lroundf(y); ++py) {
    const float level = (y - py) / fmaxf(up, 1);
    const float half = 1.6f * s * sqrtf(fmaxf(0, 1 - level * level));
    for (int px = lroundf(x - half) - 1; px <= lroundf(x + half) + 1; ++px) {
      const float edge = half - fabsf(px - x);
      shade(px, py, edge < 0 ? 0 : edge < 1.3f || up - (y - py) < 1.3f ? 64 : light / 4);
    }
  }
  const float gape = 1.05f * s * rise;
  box(x - 1.15f * s, y - gape, x + 1.15f * s, y, 0);
  teeth(x, y - gape, 2.3f * s, 0.55f * gape, 4, false, 64);
  teeth(x, y, 2.3f * s, 0.55f * gape, 5, true, 64);
  for (int side = -1; side <= 1; side += 2) {
    disc(x + side * 0.55f * s, y - 1.32f * s * rise, 0.2f * s, 64);
    dot(lroundf(x + side * 0.5f * s), lroundf(y - 1.3f * s * rise), false);
  }
  bar(x, y - up, x + 0.5f * s, y - up - 0.8f * s, 1, 64);
  disc(x + 0.5f * s, y - up - 0.8f * s, fmaxf(1, 0.16f * s), 64);
}

// A tapering arm. `lean` bends the tip sideways in meters, `reach` toward the viewer.
void drawArm(Vec at, float tall, float lean, Vec reach, float width, int extra) {
  constexpr int Steps = 14;
  const float writhe = eye.ms * 0.0004f + at.x;
  float lastX = 0, lastY = 0;
  for (int i = 0; i <= Steps; ++i) {
    const float t = float(i) / Steps, bend = t * t;
    const Point3 p = seen(at + reach * bend + eye.right * (lean * bend + 0.25f * t * wavy(writhe + t)),
                          tall * (t - 0.12f * bend) - 0.2f);
    if (p.z < 0.5f)
      return;
    const float s = Focal / p.z, x = screenX(p), y = screenY(p);
    const float half = fmaxf(0.5f, width * (1 - 0.82f * t) * s);
    const int light = brightness(p, x, y) + extra;
    const float down = i ? fmaxf(1, fabsf(lastY - y)) : 1;
    for (float dy = 0; dy <= down; ++dy) {
      const float cx = i ? x + (lastX - x) * dy / down : x;
      const int from = lroundf(cx - half), to = lroundf(cx + half);
      const int py = lroundf(y + dy);
      for (int px = from < 0 ? 0 : from; px <= to && px < Width; ++px) // round: bright along one side
        shade(px, py, px == from && light > 6 ? 64 : light * (to - px + 1) / (to - from + 2));
    }
    if (half > 2.5f && light > 8 && i % 2)
      disc(x - half * 0.35f, y, half * 0.24f, 0);
    lastX = x;
    lastY = y;
  }
}

void drawSleeper(const Sleeper &s, int index) {
  if (s.rest > 5)
    return; // it has gone under
  const float shake = s.wake > 0.35f ? s.wake * 0.5f * wavy(eye.ms * 0.004f) : 0;
  drawArm(s.at, 4.4f + 2 * part(index * 7) + s.wake * 2.5f, 3 * (part(index * 7 + 1) - 0.5f) + shake,
          {0, 0}, 0.7f, 0);
  foam(s.at, 0.9f, index * 77, 30); // it glows where it breaks the surface
}

void drawSlam(const Slam &s) {
  const float rise = clamp(s.time / 1.4f, 0, 1);
  const float fall = clamp((s.time - Slam::Falls + 0.5f) * 2, 0, 1);
  const float drop = fall * fall;
  drawArm(s.from, 10 * rise * (1 - 0.85f * drop) + 0.3f, 0.9f, (s.at - s.from) * drop, 0.95f, 14);
  foam(s.from, 1.3f, 5, 60);
  // White water where it is about to land.
  for (int i = 0; i < 26; ++i) {
    const float angle = (i + part(i + eye.ms / 90)) * 0.2417f;
    const Point3 p = seen(s.at + toward(angle) * (Slam::Reach * (0.75f + 0.3f * part(i * 3))),
                          s.time > Slam::Falls ? part(i + eye.ms / 60) * 3 : 0.1f);
    if (p.z > 0.6f)
      disc(screenX(p), screenY(p), s.time > Slam::Falls ? 1 : 0, 64);
  }
}

void drawTheEye(const Eye &e) {
  float up = 1;
  if (e.state == Eye::Dying)
    up = clamp(e.timer / 4, 0, 1);
  else if (e.state == Eye::Hurt)
    up = clamp(e.timer / 1.2f, 0.05f, 1);
  const float height = 8.5f * up;
  const Point3 p = seen(e.at, height - 4.2f);
  if (p.z < 1 || e.state == Eye::Gone)
    return;
  const float s = Focal / p.z, x = screenX(p) + (e.state >= Eye::Hurt ? 0.3f * s * wavy(eye.ms * 0.01f) : 0);
  const float y = screenY(p), water = screenY(seen(e.at, 0));
  const int light = brightness(p, x, y);
  // Arms on both sides of a great head.
  for (int side = -1; side <= 1; side += 2)
    for (int i = 0; i < 2; ++i)
      drawArm(e.at + eye.right * (side * (6 + 2.4f * i)), (10 - 3 * i) * up, side * (2 + i), {0, 0}, 0.9f, 8);
  const float r = 5 * s;
  for (int py = floorf(y - r); py <= water; ++py) {
    const float v = (py - y) / r;
    const float half = v < 0 ? r * sqrtf(fmaxf(0, 1 - v * v)) : r * (1 + 0.12f * v);
    for (int px = lroundf(x - half); px <= lroundf(x + half); ++px) {
      const float edge = 1 - fabsf(px - x) / fmaxf(half, 1);
      shade(px, py, edge * half < 1.2f ? 40 + light : int((6 + light) * edge * 0.7f));
    }
  }
  // The lid opens around a slit pupil that follows the boat.
  const float wide = 3.7f * s;
  const float open = e.state == Eye::Open ? clamp((e.opensFor() - e.timer) * 3, 0.1f, 1) : 0.07f;
  const float tall = 2.3f * s * open;
  for (int px = lroundf(x - wide); px <= lroundf(x + wide); ++px) {
    const float u = (px - x) / wide, half = tall * (1 - u * u);
    for (int py = lroundf(y - half); py <= lroundf(y + half); ++py)
      shade(px, py, 64);
  }
  if (e.state == Eye::Open) {
    const float squeeze = 1 - 0.75f * e.burn;
    const float look = 0.7f * s * wavy(eye.ms * 0.0003f);
    for (int py = lroundf(y - tall * 0.92f); py <= lroundf(y + tall * 0.92f); ++py) {
      const float v = (py - y) / fmaxf(tall, 1);
      const float half = 0.9f * s * squeeze * (1 - v * v);
      for (int px = lroundf(x + look - half); px <= lroundf(x + look + half); ++px)
        dot(px, py, false);
    }
    if (e.burn > 0.1f) // smoke
      for (int i = 0; i < 12; ++i) {
        const float t = part(i + eye.ms / 400) + (eye.ms % 400) / 400.0f;
        dot(lroundf(x + (part(i * 5) - 0.5f) * 3 * s), lroundf(y - tall - t * 2 * s));
      }
  }
}

void drawLighthouse(const Game *game) {
  const bool lit = !game || game->towerLit();
  const Point3 foot = seen({0, 0}, 0);
  if (foot.z < 1)
    return;
  static const Rock island[] = {{{0, 0}, 5, 2.6f, 5}, {{3.2f, 1.5f}, 2.6f, 1.6f, 40}, {{-3, -2}, 2.4f, 1.9f, 77}};
  eye.homely = lit ? 9 : 0;
  for (const Rock &r : island)
    drawRock(r);
  eye.homely = 0;
  const float s = Focal / foot.z, x = screenX(foot);
  auto at = [&](float h) { return screenY(seen({0, 0}, h)); };
  const float top = at(13.2f), bottom = at(1.8f);
  // Its own lamp keeps the tower faintly visible, so home is never lost.
  for (int y = lroundf(top); y <= lroundf(bottom); ++y) {
    const float t = (bottom - y) / fmaxf(bottom - top, 1);
    const float half = (1.9f - 0.65f * t) * s;
    const bool band = int(t * 5) % 2;
    const int from = lroundf(x - half), to = lroundf(x + half);
    const int light = brightness(foot, x, y) + (lit ? 10 : 2);
    for (int px = from; px <= to; ++px) {
      const float round = 1 - 0.6f * float(px - from) / fmaxf(to - from, 1);
      shade(px, y, (px == from || px == to) && s > 1.2f ? (lit ? 64 : 24 + light)
                   : band ? light * round * 0.25f : light * round + (lit ? 14 : 0));
    }
  }
  const float gallery = at(13.2f), roof = at(16.4f), lamp = at(14.7f);
  box(x - 1.9f * s, gallery - 0.25f * s, x + 1.9f * s, gallery, 64);
  box(x - 1.05f * s, at(15.6f), x + 1.05f * s, gallery - 0.3f * s, lit ? 64 : 0);
  if (s > 2)
    for (int side = -1; side <= 1; side += 2)
      line(x + side * 1.05f * s, at(15.6f), x + side * 1.05f * s, gallery, 64);
  for (int y = lroundf(roof); y <= lroundf(at(15.6f)); ++y) {
    const float half = 1.3f * s * (y - roof) / fmaxf(at(15.6f) - roof, 1);
    for (int px = lroundf(x - half); px <= lroundf(x + half); ++px)
      dot(px, y);
  }
  if (lit) {
    // Rays grow as the beam comes round.
    const float toViewer = wrap(bearing(eye.at) - (game ? game->tower : eye.ms * 0.0007f));
    const float glare = fmaxf(0, 1 - fabsf(toViewer) * 1.6f);
    const float r = 1.5f + 9 * glare * glare;
    for (int i = 0; i < 8; ++i)
      line(x, lamp, x + r * (i % 2 ? 0.6f : 1) * wavy(i / 8.0f),
           lamp + r * (i % 2 ? 0.6f : 1) * wavy(i / 8.0f + 0.25f));
    disc(x, lamp, fmaxf(0.6f, 0.5f * s) + 2 * glare, 64);
  }
  if (lit && s > 2) { // the door, and the lamp on the jetty
    box(x - 0.35f * s, at(3.3f), x + 0.35f * s, at(1.9f), 64);
  }
}

// The tower's beam as a shaft through the mist.
void drawTowerBeam(float angle) {
  const Vec along = toward(angle);
  const Vec across = {along.z, -along.x};
  constexpr float Long = 85;
  auto wedge = [&](float spread, int level) {
    const Point3 corners[] = {seen({0, 0}, LanternHeight + 0.3f), seen({0, 0}, LanternHeight - 0.6f),
                              seen(along * Long + across * spread, LanternHeight - 7),
                              seen(along * Long - across * spread, LanternHeight + 7)};
    // Additive, so stars and rocks stay visible through it.
    float px[8], py[8];
    int n = 0;
    for (int i = 0; i < 4; ++i) {
      const Point3 &a = corners[i], &b = corners[(i + 1) % 4];
      if (a.z >= 1) {
        px[n] = screenX(a);
        py[n++] = screenY(a);
      }
      if ((a.z >= 1) != (b.z >= 1)) {
        const float t = (1 - a.z) / (b.z - a.z);
        const Point3 cut = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, 1};
        px[n] = screenX(cut);
        py[n++] = screenY(cut);
      }
    }
    for (int x = 0; n > 2 && x < Width; ++x) {
      float top = 1e6f, bottom = -1e6f;
      for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        if ((px[i] <= x) == (px[j] <= x))
          continue;
        const float y = py[i] + (py[j] - py[i]) * (x - px[i]) / (px[j] - px[i]);
        top = fminf(top, y);
        bottom = fmaxf(bottom, y);
      }
      for (int y = fmaxf(0, top); y <= bottom && y < rows; ++y)
        glow(x, y, level);
    }
  };
  wedge(4, 15);
  wedge(1, 26);
}

// A storm wave is a wall across the whole sea.
void drawWave(const Wave &w) {
  const Vec from = toward(w.from);
  const float tall = 3.4f * clamp((48 - w.ahead) / 20, 0.2f, 1);
  for (int x = 0; x < Width; ++x) {
    const float across = (x - 31.5f) / Focal;
    const float facing = dot(eye.ahead + eye.right * across, from);
    const float depth = w.ahead / facing;
    if (depth < 1.5f || depth > 70)
      continue;
    const float ragged = 1 + 0.12f * wavy(x * 0.09f + eye.ms * 0.0006f) + 0.06f * wavy(x * 0.31f);
    const float scale = Focal / depth, base = horizonAt(x) + eye.height * scale;
    const int top = lroundf(base - tall * ragged * scale), bottom = lroundf(base);
    const int crest = 1 + int(0.35f * scale);
    const float light = lampAt(depth) * 1.1f;
    for (int y = top; y <= bottom; ++y) {
      if (!inside(x, y))
        continue;
      const float down = float(y - top) / fmaxf(bottom - top, 1);
      const bool foamy = y - top < crest || (y - top < crest * 3 && part(x * 13 + y + eye.ms / 120) > 0.72f);
      shade(x, y, foamy ? 64 : int(light * lampOn(x, y) * (1 - 0.6f * down)) + int(eye.flash * eye.flash * 20) + 2);
    }
  }
}

// ---- The boat ----

void drawBoat(const Game &g, float sway) {
  // Boat space: right, height above the water, forward. It turns under the viewer.
  const float turn = g.heading - eye.yaw;
  const float c = cosf(turn), s = sinf(turn);
  const float sinking = g.phase == Game::Sinking ? g.phaseMs / 2600.0f : 0;
  auto at = [&](float x, float h, float z) -> Point3 {
    return {x * c + z * s, h - eye.height - sinking * 0.9f, z * c - x * s};
  };
  const int body = int(eye.day * 9 + eye.flash * eye.flash * 14);

  // The beam shows a little in the air, and a lot in fog.
  const Point3 lampAt3 = at(0, LampUp, LampAhead);
  const bool lampShown = lampAt3.z > NearPlane;
  if (eye.day < 0.5f) {
    const int mist = (eye.fog ? 22 : 7) * eye.power;
    for (int y = 0; mist && y < Height; ++y) {
      for (int x = eye.first[y]; x <= eye.last[y]; ++x)
        glow(x, y, mist * lampOn(x, y) >> 6);
    }
  }

  // Hull: a dark shape with a lit rim.
  static constexpr float Rim[][3] = {{0, 0.68f, 1.58f}, {0.2f, 0.6f, 1.36f}, {0.38f, 0.54f, 1.02f},
                                     {0.5f, 0.5f, 0.6f}, {0.54f, 0.5f, 0.1f}};
  constexpr int Ribs = 5;
  for (int i = 0; i + 1 < Ribs; ++i) {
    const Point3 slab[] = {at(-Rim[i][0], Rim[i][1], Rim[i][2]), at(Rim[i][0], Rim[i][1], Rim[i][2]),
                           at(Rim[i + 1][0], Rim[i + 1][1], Rim[i + 1][2]),
                           at(-Rim[i + 1][0], Rim[i + 1][1], Rim[i + 1][2])};
    polygon(slab, 4, {i % 2 ? body : body / 2, 0});
  }
  // Water comes in as planks break.
  const int lost = MaxHull - g.hull;
  if (lost && !sinking) {
    for (int i = 0; i < lost * 14; ++i) {
      const float z = 0.45f + 0.9f * part(i * 3), x = (part(i * 3 + 1) - 0.5f) * 0.7f;
      const Point3 p = at(x + 0.03f * wavy(eye.ms * 0.0007f + part(i)), 0.3f, z);
      if (p.z > NearPlane && (eye.ms / 200 + i) % 3) {
        const int px = lroundf(screenX(p)), py = lroundf(screenY(p));
        dot(px, py);
        dot(px + 1, py);
      }
    }
  }
  for (int side = -1; side <= 1; side += 2) {
    for (int i = 0; i + 1 < Ribs; ++i) {
      line3(at(side * Rim[i][0], Rim[i][1], Rim[i][2]), at(side * Rim[i + 1][0], Rim[i + 1][1], Rim[i + 1][2]));
      line3(at(side * Rim[i][0] * 0.88f, Rim[i][1], Rim[i][2] - 0.07f),
            at(side * Rim[i + 1][0] * 0.88f, Rim[i + 1][1], Rim[i + 1][2] - 0.07f), 34);
    }
  }
  line3(at(-0.4f, 0.48f, 0.86f), at(0.4f, 0.48f, 0.86f));
  line3(at(-0.36f, 0.48f, 0.98f), at(0.36f, 0.48f, 0.98f));

  // Oars reach forward to catch the water, then sweep back past the viewer.
  for (int i = 0; i < 2; ++i) {
    const Oar &oar = g.oars[i];
    const float side = i ? 1 : -1;
    float swing = 0.45f, lift = 0.25f; // resting, out of the water
    if (oar.phase > 0) {
      const float pull = oar.pulling() ? oar.phase / Oar::PullEnds
                                       : 1 - (oar.phase - Oar::PullEnds) / (1 - Oar::PullEnds);
      const float eased = 0.5f - 0.5f * cosf(pull * Pi);
      swing = oar.way > 0 ? eased : 1 - eased;
      lift = oar.pulling() ? -0.12f : 0.3f;
    }
    const float angle = 1.18f - 0.85f * swing;
    const float reach = 1.75f, lockX = side * 0.5f, lockZ = 0.9f;
    const Point3 blade = at(lockX + side * reach * cosf(angle), lift + sway * 0.1f * side, lockZ + reach * sinf(angle));
    const Point3 tip = at(lockX + side * (reach + 0.5f) * cosf(angle), lift - 0.05f, lockZ + (reach + 0.5f) * sinf(angle));
    const Point3 grip = at(lockX - side * 0.25f * cosf(angle), 0.85f, lockZ - 0.35f * sinf(angle));
    line3(grip, blade);
    if (blade.z > 0.6f && tip.z > 0.6f)
      bar(screenX(blade), screenY(blade), screenX(tip), screenY(tip), 3.2f, 64);
    if (oar.pulling() && oar.phase < 0.35f && tip.z > 0.6f)
      for (int n = 0; n < 3 + 5 * oar.power; ++n)
        dot(lroundf(screenX(tip) + (part(n + eye.ms / 50) - 0.5f) * 13),
            lroundf(screenY(tip) - part(n * 7 + eye.ms / 50) * 9 * oar.power));
  }

  // The lamp on its post.
  if (lampShown) {
    const Point3 foot = at(0, 0.66f, 1.56f);
    line3(foot, lampAt3);
    const float x = screenX(lampAt3), y = screenY(lampAt3);
    box(x - 2, y - 3, x + 2, y + 2, 0);
    line(x - 2, y - 3, x + 2, y - 3);
    line(x - 2, y + 2, x + 2, y + 2);
    line(x - 1, y - 4, x + 1, y - 4);
    if (eye.power > 0.03f)
      box(x - 1, y - 2, x + 1, y + 1, eye.power * 90);
    dot(lroundf(x) - 2, lroundf(y));
    dot(lroundf(x) + 2, lroundf(y));
  }

  // Passengers, seen from behind. They turn toward whatever is coming.
  const Lurker *threat = g.threat();
  for (int place = 0; place < Seats; ++place) { // the farthest first
    const Soul *found = nullptr;
    for (const Soul &s : g.souls)
      if (s.state == Soul::Aboard && s.seat == place)
        found = &s;
    if (!found)
      continue;
    const Soul &soul = *found;
    static constexpr float Places[Seats][2] = {{0.0f, 1.12f}, {-0.23f, 0.84f}, {0.24f, 0.8f}};
    const Point3 head = at(Places[place][0], 0.98f, Places[place][1]);
    if (head.z < 0.4f)
      continue;
    const float x = screenX(head), y = screenY(head), r = 0.125f * Focal / head.z;
    const float around = threat ? wrap(bearing(threat->at - g.boat) - eye.yaw) : 0;
    const int top = lroundf(y + r * 1.35f), tall = lroundf(r * 1.9f);
    for (int i = 0; i <= tall; ++i) { // shoulders
      const int round = i < 3 || i > tall - 3 ? (i < tall - i ? 3 - i : 3 - tall + i) : 0;
      const int from = lroundf(x - r * 1.85f) + round, to = lroundf(x + r * 1.85f) - round;
      span(from, to, top + i, 64);
      if (i && i < tall)
        span(from + 1 + round / 2, to - 1 - round / 2, top + i, 10 + body);
    }
    disc(x, y, r + 1, 0);
    disc(x, y, r, 64);
    const int kind = soul.who % 4;
    if (soul.who == 2 || soul.who == 14) { // ears
      for (int side = -1; side <= 1; side += 2)
        bar(x + side * r * 0.8f, y - r * 0.6f, x + side * r * 1.0f, y - r * 1.5f, 2, 64);
      disc(x, y, r - 1.5f, 12);
    } else if (kind == 0) { // knitted cap
      box(x - r * 0.7f, y + 1, x + r * 0.7f, y + r - 1.6f, 14);
      disc(x, y - r * 1.15f, r * 0.3f, 64);
    } else if (kind == 1) { // dark hair
      disc(x, y - 0.5f, r - 1.2f, 6);
    } else if (kind == 2) { // bald, with a ring of hair
      box(x - r, y + r * 0.35f, x + r, y + r, 20);
    } else { // bun
      disc(x, y - r * 1.1f, r * 0.45f, 64);
      disc(x, y, r - 1.2f, 20);
    }
    if (threat && fabsf(around) > 0.3f) { // points
      const float side = around > 0 ? 1 : -1;
      bar(x + side * r * 1.2f, y + r * 1.9f, x + side * r * 3.2f, y + r * 0.6f, 2.4f, 64);
    }
  }
}

void drawRain(const Game &g) {
  for (int i = 0; i < 46; ++i) {
    const uint32_t drop = mix(i + g.ageMs / 33 * 64);
    const int x = drop & 63, y = drop >> 6 & 127;
    if (lampOn(x, y) > 18 || eye.flash > 0.3f || i < 5)
      for (int j = 0; j < 4; ++j)
        dot(x - j / 2, y + j);
  }
}

void drawBolt(uint32_t seed) {
  float x = 8 + 48 * part(seed);
  for (int y = 0; y < eye.horizon && y < rows; ++y) {
    if (y % 5 == 0)
      seed = mix(seed);
    x += ((seed & 255) / 127.5f - 1) * 1.1f;
    for (int dx = 0; dx < 2; ++dx)
      dot(lroundf(x) + dx, y);
  }
}

void drawDaylight() {
  // The sun, clear of the horizon at last.
  const float across = wrap(eye.sun - eye.yaw);
  if (fabsf(across) < 1) {
    const float x = 32 + Focal * tanf(across), y = eye.horizon - 21 * eye.day;
    disc(x, y, 9, 0);
    disc(x, y, 7, 64);
  }
  for (int i = 0; i < 5; ++i) { // gulls
    const float t = eye.ms * 0.00005f + part(i * 11);
    const float x = 80 * (t - floorf(t)) - 8, y = 16 + 18 * part(i * 11 + 1) + 3 * wavy(t * 7);
    const float flap = 2 * wavy(eye.ms * 0.002f + part(i));
    line(x - 3, y - flap, x, y, 64);
    for (int j = 0; j < 4; ++j) {
      dot(lroundf(x - j), lroundf(y - flap * j / 3), false);
      dot(lroundf(x + j), lroundf(y - flap * j / 3), false);
    }
  }
}

struct Thing { float far; uint8_t kind, index; };
enum { ARock, ASoul, ABarrel, ALurker, AFalse, ASleeper, ASlam, AWave, TheEye, TheTower };

void prepare(const Game &g) {
  const float t = g.ageMs * 0.001f;
  const float rough = g.plan.storm ? 1 : g.plan.fog ? 0.25f : 0.4f;
  float pitch = rough * (2.6f * sinf(t * 1.15f) + 1.2f * sinf(t * 2.3f + 1));
  float roll = rough * 0.05f * sinf(t * 0.83f) - g.turning * 0.05f;
  float height = EyeHeight + rough * 0.12f * sinf(t * 0.95f + 2);
  if (g.wave.on && g.wave.ahead < 12) {
    // Up the face of the wave, over the top and down its back.
    const float w = g.wave.ahead, side = g.wave.from - g.heading;
    const float slope = w * expf(-w * w / 40) * 0.24f;
    pitch += 17 * slope * cosf(side);
    roll += 0.3f * slope * sinf(side);
    height += 2.6f * expf(-w * w / 40);
  }
  const uint32_t shake = mix(g.ageMs / 30);
  const float jolt = g.jolt * 9;
  eye.ms = g.ageMs;
  eye.fog = g.plan.fog;
  eye.flash = g.flash;
  eye.lightning = g.lightning;
  eye.day = 0;
  eye.sun = bearing(g.boat) + 0.22f;
  if (g.phase == Game::Dawn) {
    const float wait = g.night == LastNight ? 2.5f : 0.3f;
    eye.day = clamp((g.phaseMs * 0.001f - wait) / (g.night == LastNight ? 4 : 2.6f), 0, 1);
  }
  lookFrom(g.boat, height, g.viewAngle(), 50 + pitch + ((shake & 7) - 3.5f) * jolt * 0.28f,
           roll + ((shake >> 3 & 7) - 3.5f) * jolt * 0.006f);
  float power = g.oil > 0 ? 1 : 0.3f;
  if (g.oil < 25 && g.oil > 0) // guttering
    power = mix(g.ageMs / 70) % 100 < 60 + g.oil * 1.6f ? 1 : 0.55f;
  if (g.phase == Game::Sinking)
    power *= fmaxf(0, 1 - g.phaseMs / 1200.0f);
  const float turn = g.heading - eye.yaw;
  aimLamp(g.lampAngle(), g.sight(), power,
          {LampAhead * sinf(turn), LampUp - eye.height, LampAhead * cosf(turn)});
}
}

void drawNight(uint8_t *buffer, const Game &g) {
  frame = buffer;
  rows = Height;
  prepare(g);
  drawSky();
  if (eye.lightning && eye.flash > 0.55f)
    drawBolt(g.ageMs / 700);
  if (eye.day > 0)
    drawDaylight();
  drawSea(&g);

  // Paint from far to near.
  Thing things[MaxRocks + MaxSouls + MaxBarrels + MaxLurkers + MaxFalse + MaxSleepers + 5];
  int count = 0;
  const float limit = eye.flash > 0 || eye.day > 0 ? 80 : fmaxf(eye.reach, 24) + 6;
  auto add = [&](Vec at, int kind, int index, float size, float farthest) {
    const Point3 p = seen(at, 0);
    if (p.z < -size || p.z > farthest || fabsf(p.x) > p.z * 0.75f + size + 2)
      return;
    int i = count++;
    for (; i > 0 && things[i - 1].far < p.z; --i)
      things[i] = things[i - 1];
    things[i] = {p.z, uint8_t(kind), uint8_t(index)};
  };
  for (int i = 0; i < g.rockCount; ++i)
    add(g.rocks[i].at, ARock, i, g.rocks[i].radius, limit);
  for (int i = 0; i < MaxSouls; ++i)
    if (g.souls[i].state == Soul::Waiting)
      add(g.souls[i].at, ASoul, i, 1, 80);
  for (int i = 0; i < MaxBarrels; ++i)
    if (g.barrelThere[i])
      add(g.barrels[i], ABarrel, i, 1, limit);
  for (int i = 0; i < MaxLurkers; ++i)
    if (g.lurkers[i].state != Lurker::Away)
      add(g.lurkers[i].at, ALurker, i, 1, 45);
  for (int i = 0; i < MaxFalse; ++i)
    if (g.falseLights[i].state != FalseLight::Away)
      add(g.falseLights[i].at, AFalse, i, 1, 60);
  for (int i = 0; i < g.plan.sleepers; ++i)
    add(g.sleepers[i].at, ASleeper, i, 1, fmaxf(limit, 32));
  for (int i = 0; i < 2; ++i)
    if (g.slams[i].time > 0)
      add(g.slams[i].from, ASlam, i, 9, 60);
  if (g.wave.on && g.wave.ahead > 2)
    add(eye.at + eye.ahead * g.wave.ahead, AWave, 0, 1, 60);
  if (g.eye.state != Eye::None)
    add(g.eye.at, TheEye, 0, 4, 80);
  add({0, 0}, TheTower, 0, 6, 200);

  for (int i = 0; i < count; ++i) {
    const int n = things[i].index;
    switch (things[i].kind) {
      case ARock:
        drawRock(g.rocks[n]);
        break;
      case ASoul: {
        const Soul &s = g.souls[n];
        // Now and then a match is struck. The false ones do the same.
        const bool match = (g.ageMs + s.who * 1370) % 5200 < 650 && !s.answering;
        drawFigure(s.at, s.who, s.lit || s.answering > 0 || eye.day > 0, false,
                   match || (s.answering > 0 && g.ageMs / 110 % 2));
        break;
      }
      case ABarrel:
        drawBarrel(g.barrels[n]);
        break;
      case ALurker:
        drawLurker(g.lurkers[n]);
        break;
      case AFalse: {
        const FalseLight &f = g.falseLights[n];
        if (f.state == FalseLight::Exposed)
          drawAngler(f);
        else
          drawFigure(f.at, 40 + n, false, true, (g.ageMs + n * 1910) % 5200 < 650);
        break;
      }
      case ASleeper:
        drawSleeper(g.sleepers[n], n);
        break;
      case ASlam:
        drawSlam(g.slams[n]);
        break;
      case AWave:
        drawWave(g.wave);
        break;
      case TheEye:
        drawTheEye(g.eye);
        break;
      default:
        drawLighthouse(&g);
        if (g.towerLit() && eye.day < 0.6f)
          drawTowerBeam(g.tower);
        break;
    }
  }
  if (g.plan.storm && g.phase == Game::Rowing)
    drawRain(g);
  drawBoat(g, eye.roll);
  if (g.phase == Game::Sinking) { // the sea closes over the viewer
    const float t = clamp(g.phaseMs / 2100.0f, 0, 1);
    for (int x = 0; x < Width; ++x) {
      const int top = Height - lroundf(Height * t * t) + lroundf(2 * wavy(x * 0.03f + g.ageMs * 0.0008f));
      for (int y = top < 0 ? 0 : top; y < Height; ++y)
        dot(x, y, y == top);
    }
    for (int i = 0; i < 24; ++i) {
      const float up = part(i) + g.phaseMs * 0.0005f * (1 + part(i + 50));
      const int y = Height - lroundf(Height * (up - floorf(up)));
      if (y > Height - Height * t * t + 5)
        disc(Width * part(i * 7) + 2 * wavy(up * 3), y, i % 3 ? 0 : 1.2f, 64);
    }
  }
}

void drawTitle(uint8_t *buffer, uint32_t ms, int bottom) {
  frame = buffer;
  rows = bottom;
  eye.ms = ms;
  eye.fog = eye.lightning = false;
  eye.flash = eye.day = 0;
  lookFrom({0, -27}, 2.6f, -0.12f, bottom - 11, 0);
  aimLamp(0, 1, 0, {0, 0, 1});
  drawSky();
  drawSea(nullptr);
  drawLighthouse(nullptr);
  drawTowerBeam(ms * 0.0007f);
}

bool onScreen(Vec place, float height, int &x, int &y) {
  const Point3 p = seen(place, height);
  if (p.z < 0.8f)
    return false;
  x = lroundf(screenX(p));
  y = lroundf(screenY(p));
  return true;
}
}
