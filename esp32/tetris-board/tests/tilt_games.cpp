#include "GravityMaze.h"
#include "Jetpack.h"
#include "BoardGyro.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static float clamp(float value) {
  return fminf(1, fmaxf(-1, value));
}

static void testRightFacingMount() {
  // Raw board readings for each lowered edge of the upright controller.
  const struct {
    GyroRates rate;
    Acceleration held;
    Tilt expected;
  } edges[] = {
      {{-200, 0, 0}, {0, -0.34f, 0.94f}, {1, 0}},  // right
      {{200, 0, 0}, {0, 0.34f, 0.94f}, {-1, 0}},   // left
      {{0, 200, 0}, {-0.34f, 0, 0.94f}, {0, 1}},   // bottom
      {{0, -200, 0}, {0.34f, 0, 0.94f}, {0, -1}},  // top
  };
  for (const auto &edge : edges) {
    TiltFilter filter;
    for (int i = 0; i < 50; ++i)
      filter.sample({}, {0, 0, 1}, 10);
    filter.sample(BoardGyro::toControllerFrame(edge.rate), {0, 0, 1}, 33);
    const Tilt initial = filter.value(0);
    assert(initial.x * edge.expected.x + initial.y * edge.expected.y > 0.1f);
    for (int i = 0; i < 120; ++i)
      filter.sample({}, BoardGyro::toControllerFrame(edge.held), 10);
    const Tilt held = filter.value(0);
    assert(held.x == edge.expected.x && held.y == edge.expected.y);
  }
}

static void testTilt() {
  TiltFilter filter;
  const GyroRates bias = {1, -2, 0.2f};
  const Acceleration level = {0, 0, 1};
  for (int i = 0; i < 80; ++i)
    filter.sample({20, 0, 0}, level, 10);
  assert(!filter.ready());
  for (int i = 0; i < 50; ++i)
    filter.sample(bias, level, 10);
  assert(filter.ready());
  for (int i = 0; i < 500; ++i) {
    filter.sample(bias, {0.015f, -0.01f, 1}, 10);
    assert(filter.value(0).x == 0 && filter.value(0).y == 0);
  }

  // A quick rotation is visible before the accelerometer settles.
  filter.sample({1, 198, 0.2f}, level, 33);
  assert(filter.value(0).x > 0.1f);
  for (int i = 0; i < 120; ++i)
    filter.sample(bias, {-0.34f, 0, 0.94f}, 10);
  assert(filter.value(0).x == 1 && filter.value(1).y == 1);
  assert(filter.value(2).x == -1 && filter.value(3).y == -1);
  for (int i = 0; i < 120; ++i)
    filter.sample(bias, level, 10);
  assert(filter.value(0).x == 0);
}

static void solveMazes() {
  // One safe route per map. Drive the actual physics with bounded tilt,
  // including braking at each tile. Never set the ball position directly.
  const char *routes[] = {
      "RRRDRDLLLDLDRRRRDDLLLLDD",
      "DDDLDRDDUUUUUURRDDDDDDDD",
      "RRUUUULUURULDLLDLDRUULUU",
      "RRRRDDDLLLDDDRRDLLLDRRRR",
      "RRLLURRUULLURRDDDLLDLLDDDRRDLLUUUU",
      "LLLDURRRDDDDLLLDDLDRLD",
      "LULLRRRUUUUUULLULLDDDDDUUUUURRRRDDLDLD",
      "DDDDDDDLLLLUUUUUUUURRRRLDDDDDDLLDUURU"};
  assert(Maze::levelCount == sizeof(routes) / sizeof(*routes));
  for (int i = 0; i < Maze::levelCount; ++i) {
    Maze::Run run;
    run.start(i);
    assert(strlen(run.level->tiles) == Maze::Rows * Maze::Columns);
    Maze::Point target = run.ball;
    for (const char *p = routes[i]; *p && !run.won; ++p) {
      target.x += ((*p == 'R') - (*p == 'L')) * Maze::Cell;
      target.y += ((*p == 'D') - (*p == 'U')) * Maze::Cell;
      for (int frame = 0; frame < 32; ++frame) {
        float dx = target.x - run.ball.x, dy = target.y - run.ball.y;
        if (fabsf(dx) + fabsf(dy) < 0.45f)
          break;
        run.step({clamp(dx * 0.25f), clamp(dy * 0.25f)}, fabsf(dx) + fabsf(dy) < 4, 33);
      }
    }
    assert(run.won && run.unlocked() && !run.falls);
    assert(run.timeMs < run.level->par * 1000u);
    printf("Cleared %s in %.2fs\n", run.level->name, run.timeMs * 0.001);
  }
}

static void testMazeRules() {
  Maze::Run run;
  run.start(0);
  run.step({0, 1}, false, 2000);
  assert(run.ball.y < 2 * Maze::Cell);
  run.ball = Maze::center(40); // locked exit
  run.step({}, true, 8);
  assert(!run.won);
  run.ball = Maze::center(8);
  run.step({}, true, 8);
  assert(run.count == 1);
  run.ball = Maze::center(37);
  const auto before = run.timeMs;
  run.step({}, false, 8);
  assert(run.falls == 1 && run.timeMs == before + 3008);
  run.step({}, true, 500);
  assert(!run.sinkingMs && run.ball.x == run.checkpoint.x && run.ball.y == run.checkpoint.y);
  run.step({}, false, 8);
  assert(run.count == 1);
}

static void testJetpack() {
  Jetpack::Flight normal, slow;
  normal.start(1);
  slow.start(1);
  normal.step(0, false, 700);
  slow.step(0, true, 700);
  assert(slow.distance < normal.distance / 2 && slow.energy < 1);
  const float energy = slow.energy;
  slow.step(0, false, 200);
  assert(slow.energy > energy);
  normal.step(0, false, 8000);
  assert(normal.crashed); // idle pilot hits the first mine

  for (int seed = 0; seed < 100; ++seed) {
    Jetpack::Flight f;
    f.start(seed);
    for (int frame = 0; frame < 3000 && !f.crashed; ++frame) {
      const auto &next = f.sections[2];
      const auto &prev = f.sections[1];
      assert(!(next.mine && prev.mine));
      assert(abs(next.center - prev.center) <= 14);
      assert(next.center - next.halfWidth > 0 && next.center + next.halfWidth < 63);
      assert(f.passage(0).halfWidth >= 16 && f.passage(127).halfWidth >= 16);
      float target = next.center + (next.mine ? (next.offset > 0 ? -7 : 7) : next.offset);
      if (prev.mine && f.row(1) < Jetpack::PilotY + 9)
        target = prev.center + (prev.offset > 0 ? -7 : 7);
      f.step(clamp((target - f.x) * 0.085f), false, 33);
      if (frame == 170) {
        assert(f.rings == 5 && f.shield && f.chain == 5 && f.bonus == 150);
        Jetpack::Flight hit = f;
        hit.step(1, false, 700);
        assert(!hit.shield && hit.grace > 0 && !hit.crashed);
        hit.step(1, false, 2500);
        assert(hit.crashed);
      }
    }
    assert(f.distance > 2800); // reached maximum scroll speed
  }
}

int main() {
  testRightFacingMount();
  testTilt();
  solveMazes();
  testMazeRules();
  testJetpack();
  puts("Tilt, maze and jetpack tests passed");
}
