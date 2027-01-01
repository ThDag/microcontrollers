#include "Tetris.h"

namespace Tetris {
namespace {
constexpr uint16_t FullRow = (1 << Columns) - 1;

// I, O, T, S, Z, J, L in their spawn orientation.
constexpr int8_t shapes[7][4][2] = {
    {{0, 1}, {1, 1}, {2, 1}, {3, 1}}, {{1, 0}, {2, 0}, {1, 1}, {2, 1}},
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}}, {{1, 0}, {2, 0}, {0, 1}, {1, 1}},
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}}, {{0, 0}, {0, 1}, {1, 1}, {2, 1}},
    {{2, 0}, {0, 1}, {1, 1}, {2, 1}}};

// Standard (SRS) wall kicks for a counterclockwise turn, indexed by the number
// of counterclockwise turns already made. Positive y is down.
constexpr int8_t kicks[4][5][2] = {
    {{0, 0}, {1, 0}, {1, -1}, {0, 2}, {1, 2}},
    {{0, 0}, {-1, 0}, {-1, 1}, {0, -2}, {-1, -2}},
    {{0, 0}, {-1, 0}, {-1, -1}, {0, 2}, {-1, 2}},
    {{0, 0}, {1, 0}, {1, 1}, {0, -2}, {1, -2}}};
constexpr int8_t longKicks[4][5][2] = {
    {{0, 0}, {-1, 0}, {2, 0}, {-1, -2}, {2, 1}},
    {{0, 0}, {-2, 0}, {1, 0}, {-2, 1}, {1, -2}},
    {{0, 0}, {1, 0}, {-2, 0}, {1, 2}, {-2, -1}},
    {{0, 0}, {2, 0}, {-1, 0}, {2, -1}, {-1, 2}}};

constexpr uint16_t gravity[] = {700, 620, 540, 460, 390, 320, 260,
                                210, 170, 140, 115, 95,  80,  65};
constexpr int gravityLevels = sizeof(gravity) / sizeof(gravity[0]);
}

Cell Piece::cell(int index) const {
  int cx = shapes[type][index][0], cy = shapes[type][index][1];
  if (type != 1) { // the square looks the same in every rotation
    const int size = type == 0 ? 4 : 3;
    for (int i = 0; i < rotation; ++i) {
      const int previous = cx;
      cx = cy;
      cy = size - 1 - previous;
    }
  }
  return {x + cx, y + cy};
}

void Game::start(uint32_t seed) {
  *this = {};
  random = Random(seed);
  held = -1;
  combo = -1;
  for (int8_t &type : next)
    type = draw();
  spawn(takeNext());
}

// Each shuffled bag contains all seven pieces.
int8_t Game::draw() {
  if (!bagLeft) {
    bagLeft = 7;
    for (int i = 0; i < 7; ++i)
      bag[i] = i;
  }
  const int pick = random.below(bagLeft);
  const int8_t type = bag[pick];
  bag[pick] = bag[--bagLeft];
  return type;
}

int8_t Game::takeNext() {
  const int8_t type = next[0];
  for (int i = 1; i < Upcoming; ++i)
    next[i - 1] = next[i];
  next[Upcoming - 1] = draw();
  return type;
}

bool Game::fits(const Piece &piece) const {
  for (int i = 0; i < 4; ++i) {
    const Cell c = piece.cell(i);
    if (c.x < 0 || c.x >= Columns || c.y < 0 || c.y >= Rows || filled(c.x, c.y))
      return false;
  }
  return true;
}

bool Game::grounded() const {
  Piece below = active;
  ++below.y;
  return !fits(below);
}

void Game::spawn(int8_t type) {
  fallMs = lockMs = 0;
  lockResets = 0;
  active = {type, 0, 3, Hidden - 1};
  if (!fits(active)) {
    --active.y;
    over = !fits(active);
  }
}

// Moving a resting piece restarts its lock timer, within reason.
void Game::moved() {
  if (lockMs && lockResets < MaxLockResets) {
    lockMs = 0;
    ++lockResets;
  }
}

bool Game::move(int direction) {
  if (over || clearing())
    return false;
  Piece candidate = active;
  candidate.x += direction;
  if (!fits(candidate))
    return false;
  active = candidate;
  moved();
  return true;
}

bool Game::rotate() {
  if (over || clearing())
    return false;
  const auto &table = active.type == 0 ? longKicks : kicks;
  for (const auto &kick : table[active.rotation]) {
    Piece candidate = active;
    candidate.rotation = (active.rotation + 1) % 4;
    candidate.x += kick[0];
    candidate.y += kick[1];
    if (fits(candidate)) {
      active = candidate;
      moved();
      return true;
    }
  }
  return false;
}

Piece Game::ghost() const {
  Piece piece = active;
  do {
    ++piece.y;
  } while (fits(piece));
  --piece.y;
  return piece;
}

void Game::hardDrop() {
  if (over || clearing())
    return;
  const Piece landing = ghost();
  score += 2 * (landing.y - active.y);
  active = landing;
  lock();
}

bool Game::swapHeld() {
  if (over || clearing() || swapped)
    return false;
  const int8_t previous = held;
  held = active.type;
  spawn(previous < 0 ? takeNext() : previous);
  swapped = true;
  return true;
}

void Game::lock() {
  bool visible = false;
  for (int i = 0; i < 4; ++i) {
    const Cell c = active.cell(i);
    rows[c.y] |= 1 << c.x;
    visible |= c.y >= Hidden;
  }
  if (!visible) {
    over = true;
    return;
  }
  swapped = false;
  ++landed;

  int cleared = 0;
  fullRows = 0;
  for (int y = 0; y < Rows; ++y) {
    if (rows[y] == FullRow) {
      fullRows |= 1UL << y;
      ++cleared;
    }
  }
  if (!cleared) {
    combo = -1;
    spawn(takeNext());
    return;
  }

  constexpr uint16_t points[] = {0, 100, 300, 500, 800};
  uint32_t earned = points[cleared];
  if (cleared == 4 && lastWasTetris)
    earned += earned / 2;
  lastWasTetris = cleared == 4;
  earned += 50 * ++combo;
  score += earned * level();
  lines += cleared;
  clearingMs = ClearMs;
}

void Game::collapse() {
  int to = Rows - 1;
  for (int from = Rows - 1; from >= 0; --from) {
    if (!(fullRows & (1UL << from)))
      rows[to--] = rows[from];
  }
  while (to >= 0)
    rows[to--] = 0;
  fullRows = 0;
}

uint32_t Game::gravityMs() const {
  return gravity[level() > gravityLevels ? gravityLevels - 1 : level() - 1];
}

void Game::step(uint32_t ms) {
  if (over)
    return;
  if (clearing()) {
    clearingMs = ms < clearingMs ? clearingMs - ms : 0;
    if (!clearingMs) {
      collapse();
      spawn(takeNext());
    }
    return;
  }
  if (grounded()) {
    fallMs = 0;
    lockMs += ms;
    if (lockMs >= LockDelayMs)
      lock();
    return;
  }
  fallMs += ms;
  while (fallMs >= gravityMs() && !grounded()) {
    fallMs -= gravityMs();
    ++active.y;
    lockMs = 0;
  }
}
}
