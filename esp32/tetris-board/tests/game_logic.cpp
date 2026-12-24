#include "Buttons.h"
#include "GameFlow.h"
#include "Snake.h"
#include "Tetris.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

static void testButton() {
  Button b;
  uint32_t t = 100;
  b.sample(true, t);
  b.sample(true, ++t);
  assert(b.input.pressed && b.input.held); // no waiting for bounce
  int presses = 0;
  for (bool down : {false, false, true, false, false, true, true, true}) {
    b.sample(down, ++t);
    presses += b.input.pressed;
  }
  assert(!presses && b.input.held);
  int repeats = 0;
  for (int i = 0; i < 400; ++i) {
    b.sample(true, ++t);
    repeats += b.input.repeated;
  }
  assert(repeats >= 3 && repeats <= 5);
  b.sample(false, ++t);
  b.sample(false, ++t);
  assert(!b.input.held && !b.input.pressed);
  Button noise; // a single stray reading is not a press
  noise.sample(true, 100);
  noise.sample(false, 101);
  assert(!noise.input.held);
}

// Stand in for Buttons.cpp, which needs the board.
bool pins[4];
void Buttons::poll(uint32_t now) {
  for (int i = 0; i < 4; ++i)
    buttons[i].sample(pins[i], now);
}

static void testFlow() {
  Buttons buttons;
  GameFlow flow;
  uint32_t t = 1000;
  bool ready = true;
  auto press = [&](int pin) {
    int events = 0;
    for (int i = 0; i < 80; ++i) {
      pins[pin] = i < 40;
      buttons.poll(++t);
      events += flow.update(buttons, t, ready);
    }
    return events;
  };
  const int D1 = 2, D4 = 3;
  flow.open(t);
  assert(press(D1) == GameFlow::Option && flow.screen == GameFlow::Title);
  ready = false;
  assert(press(D4) == GameFlow::None && flow.screen == GameFlow::Title);
  ready = true;
  assert(press(D4) == GameFlow::Start && flow.screen == GameFlow::Playing);
  assert(press(D1) == GameFlow::None && press(D4) == GameFlow::None);
  flow.pause();
  assert(press(D4) == GameFlow::None && flow.screen == GameFlow::Playing);
  flow.pause();
  assert(press(D1) == GameFlow::Start && flow.screen == GameFlow::Playing);
  flow.finish(t);
  assert(press(D4) == GameFlow::None && flow.screen == GameFlow::Result);
  t += 600;
  assert(press(D1) == GameFlow::None && flow.screen == GameFlow::Title);
  flow.finish(t, 0);
  flow.pause(); // only play can be paused
  assert(press(D4) == GameFlow::Start && flow.screen == GameFlow::Playing);
}

using namespace Tetris;
static void testTetris() {
  Tetris::Game g;
  for (uint32_t seed = 0; seed < 50; ++seed) { // every bag holds all 7 pieces
    g.start(seed);
    int seen = 1 << g.active.type;
    for (int i = 0; i < 6; ++i) {
      memset(g.rows, 0, sizeof(g.rows));
      g.hardDrop();
      seen |= 1 << g.active.type;
    }
    assert(seen == 127);
  }

  g.start(1); // four rows with a one-wide well, filled by a vertical I
  for (int round = 0; round < 2; ++round) {
    const uint32_t before = g.score;
    for (int y = Tetris::Rows - 4; y < Tetris::Rows; ++y)
      g.rows[y] = 0x3FE;
    g.rows[Tetris::Rows - 5] = 0x010;
    g.active = {0, 1, 0, 1};
    const int shift = g.active.cell(0).x;
    g.active.x -= shift;
    const int drop = g.ghost().y - g.active.y;
    g.hardDrop();
    assert(g.clearing() && __builtin_popcount(g.fullRows) == 4);
    // Back to back pays half again, plus 50 for the combo.
    assert(g.score - before == 2u * drop + (round ? 1250 : 800));
    assert(!g.move(1) && !g.rotate());
    g.step(ClearMs);
    assert(!g.clearing() && g.rows[Tetris::Rows - 1] == 0x010 && !g.rows[Tetris::Rows - 2]);
    memset(g.rows, 0, sizeof(g.rows));
  }
  assert(g.lines == 8);

  g.start(2); // lock delay, extended by a move, but not forever
  g.active = {1, 0, 3, 1};
  g.active = g.ghost();
  g.step(LockDelayMs - 10);
  assert(g.move(1));
  g.step(LockDelayMs - 10);
  assert(!g.rows[Tetris::Rows - 1]);
  g.step(20);
  assert(g.rows[Tetris::Rows - 1]);
  g.start(2);
  g.active = {1, 0, 3, 1};
  g.active = g.ghost();
  int nudges = 0;
  for (; !g.rows[Tetris::Rows - 1] && nudges < 100; ++nudges) {
    g.step(100);
    g.move(nudges % 2 ? 1 : -1);
  }
  assert(nudges < 30);

  g.start(3); // hold: once per piece, and it comes back
  const int first = g.active.type, second = g.next[0];
  assert(g.swapHeld() && g.held == first && g.active.type == second && !g.swapHeld());
  g.hardDrop();
  assert(g.swapHeld() && g.active.type == first);

  // Four turns return every piece to where it started, even against walls.
  for (int type = 0; type < 7; ++type) {
    g.start(4);
    g.active = {int8_t(type), 0, 3, 8};
    for (int i = 0; i < 4; ++i)
      assert(g.rotate());
    assert(g.active.x == 3 && g.active.y == 8 && g.active.rotation == 0);
    for (int side : {-1, 1}) {
      for (int turns = 0; turns < 4; ++turns) {
        g.active = {int8_t(type), 0, 3, 8};
        for (int i = 0; i < turns; ++i)
          g.rotate();
        while (g.move(side)) {
        }
        assert(g.rotate());
      }
    }
  }

  g.start(5); // random play never corrupts the board and always ends
  Random r(9);
  for (uint32_t seed = 1; seed < 300; ++seed) {
    g.start(seed);
    int steps = 0;
    while (!g.over) {
      switch (r.below(6)) {
        case 0: g.move(-1); break;
        case 1: g.move(1); break;
        case 2: g.rotate(); break;
        case 3: g.swapHeld(); break;
        case 4: g.hardDrop(); break;
        default: g.step(30);
      }
      for (uint16_t row : g.rows)
        assert(row < 1024);
      assert(++steps < 100000);
    }
  }
}

static void testSnake() {
  Snake::Game g;
  g.start(1, false);
  g.food = {0, 0};
  g.turn({-1, 0}); // cannot reverse
  g.step(g.intervalMs());
  assert(g.body[0].x == Snake::Columns / 2 + 1);
  g.turn({0, -1}); // two quick turns make a U-turn
  g.turn({-1, 0});
  g.step(2 * g.intervalMs());
  assert(!g.crashed && g.heading.x == -1 && g.body[0].y == Snake::Rows / 2 - 1);
  g.step(20 * g.intervalMs());
  assert(g.crashed);

  g.start(1, true);
  g.food = {0, 0};
  g.step(Snake::Columns * g.intervalMs());
  assert(!g.crashed && g.body[0].x == Snake::Columns / 2);

  g.start(1, false);
  g.food = {int8_t(g.body[0].x + 1), g.body[0].y};
  g.step(g.intervalMs());
  assert(g.score() == 1 && g.length == 4 && !(g.food == g.body[0]));

  // Follow a loop over the whole field: fills the board and wins.
  g.start(7, false);
  while (!g.won) {
    const Snake::Point h = g.body[0];
    Snake::Point d;
    if (h.x == 0) d = h.y ? Snake::Point{0, -1} : Snake::Point{1, 0};
    else if (h.y % 2 == 0) d = h.x < Snake::Columns - 1 ? Snake::Point{1, 0} : Snake::Point{0, 1};
    else if (h.y == Snake::Rows - 1) d = {-1, 0};
    else d = h.x > 1 ? Snake::Point{-1, 0} : Snake::Point{0, 1};
    if (!(d == g.heading))
      g.turn(d);
    g.step(g.intervalMs());
    assert(!g.crashed);
  }
  assert(g.length == Snake::Capacity);
}

int main() {
  testFlow();
  testButton();
  testTetris();
  testSnake();
  puts("Button, game flow, Tetris and Snake tests passed");
}
