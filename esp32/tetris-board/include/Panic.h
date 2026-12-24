#pragma once

#include <stdint.h>
#include "Random.h"

// Micro-games that last a few seconds each, getting faster until four are lost.
// Everything here is free of drawing and hardware so tests can play it.
namespace Panic {
enum class Kind : uint8_t {
  Catch, Dodge, Whack, Find, Copy, Pump, Stop, Shake, Still, Blow, Flip, Turn, Count
};
constexpr int KindCount = static_cast<int>(Kind::Count);
constexpr uint32_t AllKinds = (1u << KindCount) - 1;
constexpr uint32_t maskOf(Kind kind) { return 1u << static_cast<int>(kind); }

// Buttons and corners share one order: left top, left bottom, right top, right bottom.
struct Input {
  bool pressed[4];
  float tilt;   // -1 to 1, positive right
  float facing; // 1 upright, -1 face down
  float spin;   // degrees per second, positive clockwise
  float jolt;   // see TiltFilter::jolt
  bool loud;
};

constexpr int PlayerY = 100;   // basket and runner, on a 64 x 116 field
constexpr int ShaftTop = 12, ShaftBottom = 96;

struct Round {
  enum Result { Running, Won, Lost };
  struct Thing { float x, y; bool on; };

  void start(Kind which, int difficulty, float speed, Random &random);
  void step(const Input &input, uint32_t ms);

  float progress() const { return float(age) / limit; }
  // Copy: the corner lit during the demonstration, or -1.
  int litCorner() const;
  bool showing() const { return progress() < ShowPart; }
  float tolerance() const; // Stop: pixels. Turn: degrees.

  static constexpr float ShowPart = 0.45f;

  Kind kind;
  int level; // 0 to 2
  Result result;
  uint32_t age, limit;

  Thing things[5];  // Catch: eggs. Dodge: rocks.
  float player;     // horizontal position
  float lift;       // Stop: height of the lift
  float angle;      // Turn: degrees so far
  float meter;      // Shake, Blow, Turn: seconds or fraction accumulated
  int target;       // corner, height, angle or side, depending on the game
  int decoy;        // Whack: corner of a bomb, or -1
  int count, goal;
  uint8_t sequence[4];
  uint32_t lastHit; // age when count last changed

private:
  void finish(Result r) { if (result == Running) result = r; }
  void hit();
  void pickCorner();
  void stepCatch();
  void stepDodge();
  Random dice;
  float startX[5];
};

struct Session {
  enum Phase { Ready, Playing, Outcome, Over };

  void start(uint32_t seed, uint32_t kinds = AllKinds);
  void step(const Input &input, uint32_t ms);
  float speed() const;

  static constexpr int MaxLives = 4;
  Phase phase;
  Round round;
  int lives, score, played;
  uint32_t phaseMs, readyMs;
  bool faster, bonusLife;

private:
  void next();
  Random random;
  uint32_t enabled, seen;
  uint8_t bag[KindCount];
  int left;
  Kind last;
};
}
