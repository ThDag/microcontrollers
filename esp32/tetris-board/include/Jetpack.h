#pragma once

#include <stdint.h>

namespace Jetpack {
constexpr int Spacing = 42, PilotY = 93, SectionCount = 6;

struct Section {
  int center, halfWidth, offset;
  bool mine, collected;
};

struct Passage {
  float center, halfWidth;
};

struct Flight {
  void start(uint32_t seed);
  void step(float tilt, bool focus, uint32_t ms);
  float row(int index) const { return PilotY + (1 - index) * Spacing + progress; }
  Passage passage(float y) const;
  float objectX(const Section &section) const;
  uint32_t score() const { return distance / 5 + bonus; }

  Section sections[SectionCount];
  float x, vx, progress, energy, grace, flash;
  uint32_t distance, bonus, rings, chain, charges;
  bool shield, slowed, crashed;

private:
  uint32_t randomState, generated;
  int choose(int n);
  Section nextSection(const Section &previous);
  void move(float tilt, bool focus, float dt);
};
}
