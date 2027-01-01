#include "NightView.h"

namespace Lighthouse {
namespace {
constexpr int Width = 64, Height = 128;
constexpr float Focal = 50;      // pixels, about 65 degrees across
constexpr float EyeHeight = 2.15f; // meters above the water
constexpr float NearPlane = 0.25f;
constexpr float LanternHeight = 15;
constexpr float Horizon = 47;    // the row it lies on in a calm sea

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

struct {
  Vec at, ahead, right;
  float height, horizon, roll;
  float yaw;
  float sight; // meters at which the air has swallowed everything
  int haze;    // the brightness things fade into on the way there
  float day, flash, sun, moon; // sun and moon: the bearings they stand at
  int phase; // of the moon: 0 when full, larger as it wanes
  bool lightning, fog, moonlit;
  int homely; // light that the tower sheds on its own rocks
  uint32_t ms;
} eye;

Point3 seen(Vec place, float height) {
  const Vec to = place - eye.at;
  return {dot(to, eye.right), height - eye.height, dot(to, eye.ahead)};
}
inline float screenX(const Point3 &p) { return 32 + Focal * p.x / p.z; }
inline float screenY(const Point3 &p) {
  return eye.horizon - Focal * p.y / p.z + eye.roll * Focal * p.x / p.z;
}
inline float horizonAt(int x) { return eye.horizon + eye.roll * (x - 32); }

// How well things show through the air, from 1 nearby to 0 at the end of sight.
inline float clearness(float far) {
  const float part = far / eye.sight;
  return part >= 1 ? 0 : 1 - part * part;
}
inline int through(float level, float far) { return eye.haze + (level - eye.haze) * clearness(far); }
inline float away(const Point3 &p) { return sqrtf(p.x * p.x + p.z * p.z); }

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

// ---- Shapes ----

// A filled convex shape, cut off where it passes behind the viewer.
void polygon(const Point3 *in, int count, int level) {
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
      set(bytes[y], bit, level > Pattern[y & 7][x & 7]);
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
// The edge between two faces.
void ridge(const Point3 &a, const Point3 &b, int level) {
  if (a.z >= NearPlane && b.z >= NearPlane)
    line(screenX(a), screenY(a), screenX(b), screenY(b), level);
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

void drawMoon() {
  const float across = wrap(eye.moon - eye.yaw);
  if (!eye.moonlit || fabsf(across) > 0.75f)
    return;
  const float x = 32 + Focal * tanf(across), y = horizonAt(x) - 19;
  disc(x, y, 8, 0); // no stars right beside it
  disc(x, y, 6, 64 * (1 - eye.day));
  if (eye.phase)
    disc(x + 13 - eye.phase * 1.4f, y - 1, 6, 0);
}

void drawSky() {
  if (eye.fog) {
    for (int y = 0; y < rows && y < eye.horizon + 6; ++y)
      span(0, Width - 1, y, eye.haze);
  } else {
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
  drawMoon();
  const int bolt = eye.lightning ? eye.flash * eye.flash * 46 : 0;
  if (!bolt && eye.day <= 0)
    return;
  for (int x = 0; x < Width; ++x) {
    const int horizon = lroundf(horizonAt(x));
    const int from = eye.day > 0 ? 0 : horizon - bolt * 6;
    for (int y = from < 0 ? 0 : from; y < horizon && y < rows; ++y) {
      const int up = horizon - y;
      int level = bolt - up / 6;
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
  const int bright = eye.flash * eye.flash * 26;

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
    const float shine = eye.moonlit && eye.day < 0.5f
                            ? fabsf(across - tanf(clamp(wrap(eye.moon - eye.yaw), -1.3f, 1.3f))) : 9;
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
    for (int y = from < 0 ? 0 : from; y < rows; ++y) {
      const float depth = eye.height * Focal / (y - horizon + 0.5f), far = depth * slant;
      if (far >= eye.sight && eye.haze) { // nothing but fog
        set(bytes[y], bit, eye.haze > Pattern[y & 7][x & 7]);
        continue;
      }
      const int d = depth > 200 ? 3200 : int(depth * 16);
      auto wave = [&](int i) { return sines[((phase[i] + d * slope[i]) >> 8) & 255]; };
      // Long waves far away, blending into small ones near the boat.
      const int fine = depth > 9 ? 0 : depth < 4 ? 64 : int((9 - depth) * 12.8f);
      int crest = wave(2);
      if (fine < 64)
        crest += (wave(0) + wave(1)) * (64 - fine) >> 6;
      if (fine)
        crest += (wave(3) + wave(4)) * fine >> 6;
      // Mostly dark water with thin bright crests, which is what makes it look
      // wet, and what lets people and rocks stand out from it.
      const int wet = crest > 165 ? 58 : crest > 105 ? 27 : crest > 0 ? 9 : 4;
      // It is calmer toward the horizon, where things are small, and ends in a
      // faint band that sets it off from the sky.
      int level = depth > 40 ? 13 : depth > 24 ? 2
                  : crest > 165 + fine ? depth > 13 ? 14 : 30 : crest > 105 + fine ? 7 : 2;
      if (shine < 0.09f && depth > 3.2f && crest > (depth > 25 ? -40 : 90))
        level += 42; // the moon's path
      if (y >= sweptFrom && y <= sweptTo)
        level += int(46 - (behind + depth * alongRay) * 0.35f) * wet >> 6;
      if (bright)
        level += bright * wet >> 6;
      if (eye.haze)
        level = through(level, far);
      if (eye.day > 0) {
        const float glitter = sun < 0.16f && crest > -60 ? 1.6f : clamp(depth / 30, 0, 1);
        level += eye.day * (crest > 105 ? 22 : 40 + 16 * glitter);
      }
      set(bytes[y], bit, level > Pattern[y & 7][x & 7]);
    }
  }
}

// ---- Things in the sea ----

void foam(Vec at, float radius, uint32_t seed, float nearest) {
  if (length(at - eye.at) - radius > fminf(nearest, eye.sight * 0.8f))
    return;
  for (int i = 0; i < 16; ++i) {
    const float angle = (i + part(seed + i)) * (2 * Pi / 16);
    const float wash = 1.05f + 0.12f * wavy(eye.ms * 0.0004f + part(seed + i + 40));
    const Point3 p = seen(at + toward(angle) * (radius * wash), 0.05f);
    if (p.z < 0.5f)
      continue;
    const int x = lroundf(screenX(p)), y = lroundf(screenY(p));
    if (!inside(x, y))
      continue;
    if ((eye.ms / 160 + i * 3) % 7 < 4 || eye.day > 0.3f) {
      dot(x, y);
      if (p.z < 9)
        dot(x + 1, y);
    }
  }
}

// Too far away for more than an outline: a bright side and a dark one.
void drawFarRock(const Rock &rock) {
  const Point3 middle = seen(rock.at, 0);
  const float far = away(middle), side = dot(toward(eye.moon), eye.right) < 0 ? -1 : 1;
  auto at = [&](float across, float up) -> Point3 {
    return {middle.x + across * rock.radius, up * rock.height - eye.height, middle.z};
  };
  const float peak = 0.2f * (rock.shape % 3 - 1.0f), waist = 0.45f + 0.15f * (rock.shape % 2);
  const Point3 whole[] = {at(-1, 0), at(-0.7f, waist), at(peak, 1), at(0.7f, waist), at(1, 0)};
  const Point3 bright[] = {at(-side * 0.15f, 0), at(peak, 1), at(side * 0.7f, waist), at(side, 0)};
  const int sky = eye.day * 20 + eye.flash * eye.flash * 20;
  polygon(whole, 5, through(sky, far));
  polygon(bright, 4, through(52 + sky, far));
  for (int i = 0; i < 4; ++i)
    ridge(whole[i], whole[i + 1], through(64, far));
}

void drawRock(const Rock &rock) {
  if (away(seen(rock.at, 0)) > 18)
    return drawFarRock(rock);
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

  // Light from the moon, or the sun, and from the tower as its beam passes.
  const Vec moon = toward(eye.moon);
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
    float light = 1 + 58 * fmaxf(0, dot(out, moon)) * grain; // black in the shade
    if (eye.lightning)
      light += swept * 30 * grain;
    else
      light += swept * 40 * fmaxf(0, dot(out, inward)) * grain;
    light += eye.day * 30 * fmaxf(0, out.x * 0.8f - out.z * 0.6f) * grain;
    light += eye.homely * (0.3f + fmaxf(0, facing));
    polygon(corners, count, through(light, far));
    if (eye.day > 0.5f)
      return;
    const int edge = through(far < 14 ? 64 : 48, far);
    ridge(corners[0], corners[count - 1], edge);
    ridge(corners[1], corners[2], edge);
    if (count == 4)
      ridge(corners[2], corners[3], edge / 2);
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
  foam(rock.at, rock.radius, seed, 16);
}

// A person on a bit of wreck. `still` is what gives a false one away.
void drawFigure(Vec at, int who, bool waving, bool still, bool candle) {
  const float bob = 0.08f * wavy(eye.ms * 0.0005f + who * 0.17f);
  const Point3 p = seen(at, bob);
  if (p.z < 0.8f)
    return;
  // Never smaller than a few pixels, so that somebody far away can be found.
  const float s = fmaxf(1.25f * Focal / p.z, 3.2f), x = screenX(p), y = screenY(p), far = away(p);
  if (candle && clearness(far * 0.7f) > 0) // light carries further than shapes
    for (int i = -2; i <= 2; ++i) {
      dot(lroundf(x + 0.45f * s) + i, lroundf(y - 1.6f * s));
      dot(lroundf(x + 0.45f * s), lroundf(y - 1.6f * s) + i);
    }
  if (clearness(far) < 0.12f)
    return;
  const float feet = y - 0.2f * s, neck = feet - 0.95f * s;
  const bool animal = who == 2 || who == 14;
  const float hop = animal && waving ? 0.12f * s * fabsf(wavy(eye.ms * 0.0025f)) : 0;
  const float wag = 0.2f * s * wavy(eye.ms * 0.003f);
  const float swing = waving ? wavy(eye.ms * 0.0016f + who * 0.3f) : 0;
  const float lean = still ? 0.13f * s : 0; // its head hangs to one side
  for (int pass = 0; pass < 2; ++pass) { // a dark outline, then the shape
    const float grow = pass ? 0 : 1.2f;
    const int level = through(pass ? 64 : 0, far);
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

// A few boards tied together, for mending the hull.
void drawPlanks(Vec at) {
  const Point3 p = seen(at, 0.06f * wavy(eye.ms * 0.0006f));
  if (p.z < 0.8f || clearness(away(p)) < 0.12f)
    return;
  const float s = fmaxf(1.3f * Focal / p.z, 2.6f), x = screenX(p), y = screenY(p);
  const int white = through(64, away(p));
  box(x - 0.75f * s - 1, y - 0.62f * s - 1, x + 0.75f * s + 1, y + 1, 0);
  for (int i = 0; i < 3; ++i) {
    const float top = y - (0.6f - 0.23f * i) * s, shift = (i % 2 ? 0.1f : -0.06f) * s;
    box(x - 0.66f * s + shift, top, x + 0.66f * s + shift, top + fmaxf(0, 0.15f * s - 1), white);
  }
  if (s > 6) // rope
    box(x - 0.1f * s, y - 0.62f * s, x + 0.08f * s, y, 0);
  // A rag on a pole, so that it can be spotted.
  const float top = y - 1.9f * s;
  box(x - 1, top - 1, x + 1, y - 0.62f * s, 0);
  box(x, top, x, y - 0.62f * s, white);
  box(x, top, x + (0.6f + 0.12f * wavy(eye.ms * 0.0011f)) * s, top + 0.45f * s, white);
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
  const float shiver = l.watched ? 0.09f * wavy(eye.ms * 0.012f) : 0;
  const float s = fmaxf(1.4f * Focal / p.z, 4.2f), x = screenX(p) + shiver * s, y = screenY(p);
  const float water = screenY(seen(l.at, 0));
  const float far = away(p);
  if (clearness(far) < 0.1f)
    return;
  auto clipped = [&](float cx, float cy, float r, int level) {
    for (int py = floorf(cy - r); py <= cy + r && py <= water; ++py) {
      const float room = r * r + 0.3f - (py - cy) * (py - cy);
      if (room >= 0)
        span(ceilf(cx - sqrtf(room)), floorf(cx + sqrtf(room)), py, level);
    }
  };
  // A back and a head, black against the water with moonlight on the rim.
  clipped(x + 1.6f * s, y + 0.3f * s, 0.6f * s, through(20, far));
  clipped(x, y - 0.5f * s, 1.02f * s + 1.5f, 0);
  clipped(x, y - 0.5f * s, 1.02f * s, through(s > 6 ? 46 : 64, far));
  clipped(x, y - 0.38f * s, 0.98f * s - 0.7f, through(s > 6 ? 4 : 0, far));
  const bool blink = !l.watched && (eye.ms + int(l.at.x * 100)) % 2900 < 130;
  const float open = l.watched ? 0.08f : 0.16f; // it does not like being stared at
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
  if (s > 5 && down == 0) {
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
  const int light = 44;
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
void drawArm(Vec at, float tall, float lean, Vec reach, float width, int light) {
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
    const int body = through(light, away(p)), rim = through(64, away(p));
    const float down = i ? fmaxf(1, fabsf(lastY - y)) : 1;
    for (float dy = 0; dy <= down; ++dy) {
      const float cx = i ? x + (lastX - x) * dy / down : x;
      const int from = lroundf(cx - half), to = lroundf(cx + half);
      const int py = lroundf(y + dy);
      for (int px = from < 0 ? 0 : from; px <= to && px < Width; ++px) // round: bright along one side
        shade(px, py, px == from ? rim : body * (to - px + 1) / (to - from + 2));
    }
    if (half > 2.5f && i % 2)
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
          {0, 0}, 0.7f, 26);
  foam(s.at, 0.9f, index * 77, 30);
}

void drawSlam(const Slam &s) {
  const float rise = clamp(s.time / 1.4f, 0, 1);
  const float fall = clamp((s.time - Slam::Falls + 0.5f) * 2, 0, 1);
  const float drop = fall * fall;
  drawArm(s.from, 10 * rise * (1 - 0.85f * drop) + 0.3f, 0.9f, (s.at - s.from) * drop, 0.95f, 30);
  foam(s.from, 1.3f, 5, 60);
}

// A dark patch ringed with white water, where an arm is about to land.
void drawLanding(const Slam &s) {
  const bool down = s.time > Slam::Falls;
  Point3 patch[6];
  for (int i = 0; i < 6; ++i)
    patch[i] = seen(s.at + toward(i * Pi / 3) * (Slam::Reach * 0.95f), 0);
  polygon(patch, 6, 0);
  for (int i = 0; i < 30; ++i) {
    const float angle = (i + 0.5f * part(i + eye.ms / 90)) * (2 * Pi / 30);
    const Point3 p = seen(s.at + toward(angle) * (Slam::Reach * (0.92f + 0.16f * part(i * 3 + eye.ms / 90))),
                          down ? part(i + eye.ms / 60) * 3 : 0.05f);
    if (p.z > 0.6f)
      disc(screenX(p), screenY(p), clamp(6 / p.z, 0.8f, 1.8f), 64);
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
  const int light = 18;
  // Arms on both sides of a great head.
  for (int side = -1; side <= 1; side += 2)
    for (int i = 0; i < 2; ++i)
      drawArm(e.at + eye.right * (side * (6 + 2.4f * i)), (10 - 3 * i) * up, side * (2 + i), {0, 0}, 0.9f, 22);
  const float r = 5 * s;
  for (int py = floorf(y - r); py <= water; ++py) {
    const float v = (py - y) / r;
    const float half = v < 0 ? r * sqrtf(fmaxf(0, 1 - v * v)) : r * (1 + 0.12f * v);
    for (int px = lroundf(x - half); px <= lroundf(x + half); ++px) {
      const float edge = 1 - fabsf(px - x) / fmaxf(half, 1);
      shade(px, py, edge * half < 1.2f ? 40 + light : int((6 + light) * edge * 0.7f));
    }
  }
  // Stared at, the lid opens wider and wider around a slit pupil.
  const float wide = 3.7f * s;
  const float open = e.state == Eye::Open ? 0.35f + 0.65f * e.wide : 0.07f;
  const float tall = 2.6f * s * open;
  for (int px = lroundf(x - wide); px <= lroundf(x + wide); ++px) {
    const float u = (px - x) / wide, half = tall * (1 - u * u);
    for (int py = lroundf(y - half); py <= lroundf(y + half); ++py)
      shade(px, py, 64);
  }
  if (e.state == Eye::Open) {
    const float squeeze = 0.55f + 0.6f * e.wide;
    const float look = 0.7f * s * wavy(eye.ms * 0.0003f);
    for (int py = lroundf(y - tall * 0.92f); py <= lroundf(y + tall * 0.92f); ++py) {
      const float v = (py - y) / fmaxf(tall, 1);
      const float half = 0.9f * s * squeeze * (1 - v * v);
      for (int px = lroundf(x + look - half); px <= lroundf(x + look + half); ++px)
        dot(px, py, false);
    }
    if (e.ready() && eye.ms / 90 % 2) // it can be hurt now
      for (int i = 0; i < 16; ++i)
        line(x + 1.15f * wide * wavy(i / 16.0f), y + 1.4f * tall * wavy(i / 16.0f + 0.25f),
             x + 1.45f * wide * wavy(i / 16.0f), y + 1.9f * tall * wavy(i / 16.0f + 0.25f));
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
  for (int y = lroundf(top); y <= lroundf(bottom); ++y) {
    const float t = (bottom - y) / fmaxf(bottom - top, 1);
    const float half = (1.9f - 0.65f * t) * s;
    const bool band = int(t * 5) % 2;
    const int from = lroundf(x - half), to = lroundf(x + half);
    const int light = 26 + (lit ? 10 : 0) + eye.day * 26;
    for (int px = from; px <= to; ++px) {
      const float round = 1 - 0.6f * float(px - from) / fmaxf(to - from, 1);
      const int level = (px == from || px == to) && s > 1.2f ? 64
                        : band ? light * round * 0.25f : light * round + (lit ? 14 : 0);
      // Its own lamp keeps the tower visible in any weather, so home is never lost.
      shade(px, y, eye.haze ? eye.haze + (level - eye.haze) * fmaxf(0.5f, clearness(away(foot))) : level);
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
    for (int y = top; y <= bottom; ++y) {
      if (!inside(x, y))
        continue;
      const float down = float(y - top) / fmaxf(bottom - top, 1);
      const bool foamy = y - top < crest || (y - top < crest * 3 && part(x * 13 + y + eye.ms / 120) > 0.72f);
      const bool streak = part(x * 7 + (y - top) / 3) > 0.86f;
      shade(x, y, foamy ? 64 : streak ? 40 : int(eye.flash * eye.flash * 40 * (1 - 0.75f * down)));
    }
  }
}

// ---- The boat ----

// Two lines of foam that spread out behind a moving boat.
void drawWake(const Game &g) {
  const float speed = length(g.velocity);
  if (speed < 0.5f)
    return;
  const Vec back = g.velocity * (-1 / speed), across = {back.z, -back.x};
  for (int i = 0; i < 44; ++i) {
    const float along = 1.8f + (i / 2) * 0.09f * speed * (3 + part(i * 5));
    const float out = (i % 2 ? 1 : -1) * (0.35f + along * 0.16f) + 0.3f * (part(i * 3 + eye.ms / 220) - 0.5f);
    const Point3 p = seen(g.boat + back * along + across * out, 0);
    if (p.z > 0.6f && part(i * 7 + eye.ms / 220) > 0.3f)
      dot(lroundf(screenX(p)), lroundf(screenY(p)));
  }
}

void drawBoat(const Game &g, float sway) {
  // Boat space: right, height above the water, forward. It turns under the viewer.
  const float turn = g.heading - eye.yaw;
  const float c = cosf(turn), s = sinf(turn);
  const float sinking = g.phase == Game::Sinking ? g.phaseMs / 2600.0f : 0;
  auto at = [&](float x, float h, float z) -> Point3 {
    return {x * c + z * s, h - eye.height - sinking * 0.9f, z * c - x * s};
  };
  const int body = int(eye.day * 9 + eye.flash * eye.flash * 14);

  // Hull: a dark shape with a bright rim, first the bow and then the stern.
  static constexpr float Rim[][3] = {{0, 0.68f, 1.58f},     {0.2f, 0.6f, 1.36f},   {0.38f, 0.54f, 1.02f},
                                     {0.5f, 0.5f, 0.6f},    {0.54f, 0.5f, 0.1f},   {0.53f, 0.5f, -0.4f},
                                     {0.47f, 0.53f, -0.95f}, {0.36f, 0.58f, -1.4f}};
  constexpr int Ribs = 8;
  for (int i = 0; i + 1 < Ribs; ++i) {
    const Point3 slab[] = {at(-Rim[i][0], Rim[i][1], Rim[i][2]), at(Rim[i][0], Rim[i][1], Rim[i][2]),
                           at(Rim[i + 1][0], Rim[i + 1][1], Rim[i + 1][2]),
                           at(-Rim[i + 1][0], Rim[i + 1][1], Rim[i + 1][2])};
    polygon(slab, 4, i % 2 ? body : body / 2);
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
  line3(at(-0.36f, 0.58f, -1.4f), at(0.36f, 0.58f, -1.4f)); // the stern, and a bench at each end
  line3(at(-0.32f, 0.57f, -1.3f), at(0.32f, 0.57f, -1.3f), 34);
  line3(at(-0.44f, 0.5f, -0.9f), at(0.44f, 0.5f, -0.9f));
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
    if (eye.flash > 0.3f || i < 16)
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
enum { ARock, ASoul, APlank, ALurker, AFalse, ASleeper, ASlam, ALanding, AWave, TheEye, TheTower };

void prepare(const Game &g) {
  const float t = g.ageMs * 0.001f;
  const float rough = g.plan.storm ? 1 : g.plan.fog ? 0.25f : 0.4f;
  float pitch = rough * (2.6f * sinf(t * 1.15f) + 1.2f * sinf(t * 2.3f + 1));
  float roll = rough * 0.05f * sinf(t * 0.83f) - g.turning * 0.05f * cosf(g.look);
  float height = EyeHeight + rough * 0.12f * sinf(t * 0.95f + 2);
  if (g.wave.on && g.wave.ahead < 12) {
    // Up the face of the wave, over the top and down its back.
    const float w = g.wave.ahead, side = g.wave.from - g.viewAngle();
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
  eye.moon = g.moon;
  eye.phase = g.night == Endless ? 5 : g.night;
  eye.moonlit = !g.plan.fog && !g.plan.storm && g.night != LastNight;
  eye.sight = g.sight();
  eye.haze = g.plan.fog ? 12 : 0;
  if (g.phase == Game::Dawn) {
    const float wait = g.night == LastNight ? 2.5f : 0.3f;
    eye.day = clamp((g.phaseMs * 0.001f - wait) / (g.night == LastNight ? 4 : 2.6f), 0, 1);
  }
  lookFrom(g.boat, height, g.viewAngle(), Horizon + pitch + ((shake & 7) - 3.5f) * jolt * 0.28f,
           roll + ((shake >> 3 & 7) - 3.5f) * jolt * 0.006f);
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
  Thing things[MaxRocks + MaxSouls + MaxPlanks + MaxLurkers + MaxFalse + MaxSleepers + 7];
  int count = 0;
  const float limit = eye.sight + 3;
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
  for (int i = 0; i < MaxPlanks; ++i)
    if (g.plankThere[i])
      add(g.planks[i], APlank, i, 1, limit);
  for (int i = 0; i < MaxLurkers; ++i)
    if (g.lurkers[i].state != Lurker::Away)
      add(g.lurkers[i].at, ALurker, i, 1, 45);
  for (int i = 0; i < MaxFalse; ++i)
    if (g.falseLights[i].state != FalseLight::Away)
      add(g.falseLights[i].at, AFalse, i, 1, 60);
  for (int i = 0; i < g.plan.sleepers; ++i)
    add(g.sleepers[i].at, ASleeper, i, 1, limit);
  for (int i = 0; i < 2; ++i)
    if (g.slams[i].time > 0) {
      add(g.slams[i].from, ASlam, i, 9, 60);
      add(g.slams[i].at, ALanding, i, 3, 60);
    }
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
        drawFigure(s.at, s.who, true, false,
                   match || (s.answering > 0 && g.ageMs / 110 % 2));
        break;
      }
      case APlank:
        drawPlanks(g.planks[n]);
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
      case ALanding:
        drawLanding(g.slams[n]);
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
  drawWake(g);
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
  eye.moonlit = true;
  eye.moon = -0.5f;
  eye.phase = eye.haze = 0;
  eye.sight = 80;
  eye.flash = eye.day = 0;
  lookFrom({0, -27}, 2.6f, -0.12f, bottom - 11, 0);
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
