#pragma once

#include <stdint.h>
#include "Random.h"

namespace Snake {
constexpr int Columns = 12, Rows = 20, Capacity = Columns * Rows;

struct Point {
  int8_t x, y;
  bool operator==(Point o) const { return x == o.x && y == o.y; }
};

struct Game {
  void start(uint32_t seed, bool wrapWalls);
  // Remembers up to two turns, so a quick U-turn is never dropped.
  void turn(Point direction);
  void step(uint32_t ms);

  int score() const { return length - 3; }
  uint32_t intervalMs() const;

  Point body[Capacity]; // head first
  int length;
  Point food, heading;
  bool wrap, crashed, won;

private:
  bool occupied(Point p, int segments) const;
  void placeFood();
  void advance();

  Random random;
  Point turns[2];
  int queued;
  uint32_t elapsedMs;
};
}
