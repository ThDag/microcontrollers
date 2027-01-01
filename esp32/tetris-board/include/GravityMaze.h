#pragma once

#include "Tilt.h"

namespace Maze {
constexpr int Cell = 12, Columns = 5, Rows = 9;
constexpr int Width = Columns * Cell, Height = Rows * Cell;
constexpr int GemCount = 3;

struct Wall {
  uint8_t x1, y1, x2, y2;
  bool empty() const { return x1 == x2 && y1 == y2; }
};

struct Level {
  const char *name;
  int par;
  const char *tiles;
  Wall walls[12];
};

extern const Level levels[];
extern const int levelCount;

struct Point {
  float x, y;
};

inline Point center(int tile) {
  return {(tile % Columns + 0.5f) * Cell, (tile / Columns + 0.5f) * Cell};
}

struct Run {
  void start(int index);
  void step(Tilt tilt, bool brake, uint32_t ms);
  bool collected(int tile) const { return gems & (1ULL << tile); }
  bool unlocked() const { return count == GemCount; }

  const Level *level;
  Point ball, velocity, checkpoint;
  uint64_t gems;
  int count, falls;
  uint32_t timeMs, sinkingMs, sparkleMs;
  float bump; // speed of the hardest knock against a wall in the last step
  bool won;

private:
  void move(Tilt tilt, bool brake, float dt);
  void collide(Wall wall);
};
}
