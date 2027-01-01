#pragma once

#include <stdint.h>
#include "Random.h"

namespace Tetris {
// Two rows above the visible field give new and rotating pieces some room.
constexpr int Columns = 10, Hidden = 2, Rows = 20 + Hidden;
constexpr int Upcoming = 3;
constexpr uint32_t LockDelayMs = 500, ClearMs = 260;
constexpr int MaxLockResets = 15;

struct Cell {
  int x, y;
};

struct Piece {
  int8_t type, rotation, x, y;
  Cell cell(int index) const;
};

struct Game {
  void start(uint32_t seed);
  void step(uint32_t ms);

  bool move(int direction);
  bool rotate(); // counterclockwise
  void hardDrop();
  bool swapHeld(); // once per piece

  bool filled(int x, int y) const { return rows[y] & (1 << x); }
  bool clearing() const { return clearingMs > 0; }
  Piece ghost() const;
  int level() const { return lines / 10 + 1; }
  uint32_t gravityMs() const;

  uint16_t rows[Rows];
  Piece active;
  int8_t held; // -1 when empty
  int8_t next[Upcoming];
  uint32_t score, lines;
  uint32_t landed; // pieces so far
  uint32_t fullRows; // bit per row, while the clear animation runs
  uint32_t clearingMs;
  bool over;

private:
  bool fits(const Piece &piece) const;
  bool grounded() const;
  void moved();
  int8_t draw();
  int8_t takeNext();
  void spawn(int8_t type);
  void lock();
  void collapse();

  Random random;
  int8_t bag[7];
  int bagLeft;
  int combo, lockResets;
  bool swapped, lastWasTetris;
  uint32_t fallMs, lockMs;
};
}
