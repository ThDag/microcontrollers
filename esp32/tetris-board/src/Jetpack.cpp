#include "Jetpack.h"
#include <math.h>

namespace Jetpack {
int Flight::choose(int n) {
  randomState = randomState * 1664525u + 1013904223u;
  return (randomState >> 8) % n;
}

Section Flight::nextSection(const Section &previous) {
  ++generated;
  // A short opening slalom teaches steering and offers a shield just
  // before the first mine. Mirror it based on the seed.
  if (generated <= 6) {
    const int sign = randomState & 1 ? 1 : -1;
    constexpr int line[] = {-5, -10, 0, 10, 6, 0};
    const int bend = line[generated - 1];
    return {32 + sign * bend, (bend == 10 || bend == -10) ? 19 : 23, 0, generated == 6, false};
  }
  // A maximum bend of 14 pixels leaves a traversable line at top speed.
  int width = 22 - int(fminf(6, generated / 9)) + choose(3);
  int center = previous.center + choose(29) - 14;
  if (center < width + 2)
    center = width + 2;
  if (center > 61 - width)
    center = 61 - width;
  const bool mine = !previous.mine && choose(3) == 0;
  int offset = mine ? (choose(2) ? 5 : -5) : choose(11) - 5;
  return {center, width, offset, mine, false};
}

void Flight::start(uint32_t seed) {
  *this = {};
  randomState = seed;
  x = 32;
  energy = 1;
  grace = 1.4f;
  sections[0] = sections[1] = {32, 26, 0, false, true};
  for (int i = 2; i < SectionCount; ++i)
    sections[i] = nextSection(sections[i - 1]);
}

Passage Flight::passage(float y) const {
  const float at = (row(0) - y) / Spacing;
  const int i = int(at);
  const float t = at - i;
  const Section &a = sections[i], &b = sections[i + 1];
  return {a.center + (b.center - a.center) * t,
          a.halfWidth + (b.halfWidth - a.halfWidth) * t};
}

float Flight::objectX(const Section &section) const {
  const int base = section.center + section.offset;
  if (!section.mine)
    return base;
  return base + 3 * sinf((distance % 160) * 0.07854f);
}

void Flight::move(float tilt, bool focus, float dt) {
  slowed = focus && energy > 0;
  if (slowed)
    energy = fmaxf(0, energy - dt * 0.45f);
  else if (!focus)
    energy = fminf(1, energy + dt * 0.08f);

  const float speed = fminf(82, 36 + distance * 0.018f);
  progress += speed * (slowed ? 0.38f : 1) * dt;
  if (progress >= Spacing) {
    progress -= Spacing;
    for (int i = 1; i < SectionCount; ++i)
      sections[i - 1] = sections[i];
    sections[SectionCount - 1] = nextSection(sections[SectionCount - 2]);
  }
  distance = (generated - (SectionCount - 2)) * Spacing + uint32_t(progress);
  grace = fmaxf(0, grace - dt);
  flash = fmaxf(0, flash - dt);
  vx += (tilt * 96 - vx) * dt / (0.055f + dt);
  x += vx * dt;

  const Passage tunnel = passage(PilotY);
  const float margin = tunnel.halfWidth - 3;
  bool hit = fabsf(x - tunnel.center) >= margin;
  for (int i = 1; i <= 2; ++i) {
    Section &s = sections[i];
    if (s.collected)
      continue;
    const float dy = row(i) - PilotY;
    if (dy > 7) {
      if (!s.mine)
        chain = 0;
      s.collected = true;
      continue;
    }
    if (dy < -7)
      continue;
    const float dx = objectX(s) - x;
    if (dx * dx + dy * dy > 49)
      continue;
    s.collected = true;
    if (s.mine) {
      hit = true;
    } else {
      ++rings;
      if (chain < 5)
        ++chain;
      bonus += 10 * chain;
      energy = fminf(1, energy + 0.26f);
      flash = 0.32f;
      if (!shield && ++charges == 5) {
        shield = true;
        charges = 0;
      }
    }
  }
  if (hit && grace <= 0) {
    if (!shield) {
      crashed = true;
      return;
    }
    shield = false;
    grace = 1.3f;
    chain = 0;
    x = tunnel.center;
    vx = 0;
  }
  if (grace > 0)
    x = fmaxf(tunnel.center - margin + 1, fminf(tunnel.center + margin - 1, x));
}

void Flight::step(float tilt, bool focus, uint32_t ms) {
  while (ms && !crashed) {
    const uint32_t stepMs = ms > 8 ? 8 : ms;
    move(tilt, focus, stepMs * 0.001f);
    ms -= stepMs;
  }
}
}
