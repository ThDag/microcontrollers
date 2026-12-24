#include "GravityMaze.h"
#include "BoardGyro.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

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

static void testGestures() {
  TiltFilter filter;
  const GyroRates bias = {1, -2, 0.5f};
  assert(filter.facing() == 1 && filter.jolt({900, 0, 0}, {}) == 0);
  for (int i = 0; i < 60; ++i)
    filter.sample(bias, {0, 0.3f, 0.95f}, 10); // held at an angle
  assert(filter.facing() > 0.99f && filter.jolt(bias, {0, 0.3f, 0.95f}) < 0.05f);
  assert(filter.spin({1, -2, -89.5f}) == 90); // clockwise is positive
  assert(filter.jolt({301, -2, 0.5f}, {0, 0.3f, 1.95f}) > 1.5f);
  float angle = atan2f(0.3f, 0.95f);
  auto turn = [&](float degreesPerSecond, int samples) {
    for (int i = 0; i < samples; ++i) {
      angle += degreesPerSecond * 0.01f * 0.017453f;
      filter.sample({1 + degreesPerSecond, -2, 0.5f}, {0, sinf(angle), cosf(angle)}, 10);
    }
  };
  turn(450, 40);
  assert(filter.facing() < -0.95f);
  turn(-450, 40);
  assert(filter.facing() > 0.9f);
}

static void testTurning() {
  // Flat, upright or in between, the same turn of the body reads the same.
  for (float lean : {0.0f, 0.6f, 1.2f, 1.5708f}) {
    const Acceleration up = {0, sinf(lean), cosf(lean)};
    TiltFilter filter;
    assert(filter.turn({0, 0, -50}) == 0);
    for (int i = 0; i < 60; ++i)
      filter.sample({}, up, 10);
    const float rate = 50; // clockwise from above is negative around "up"
    const float right = filter.turn({0, -rate * up.y, -rate * up.z});
    assert(fabsf(right - rate) < 1);
    assert(fabsf(filter.turn({0, rate * up.y, rate * up.z}) + rate) < 1);
    assert(fabsf(filter.turn({rate, 0, 0})) < 1); // tipping toward you is not a turn
  }
  // Moving a little during calibration would leave the lamp drifting.
  TiltFilter filter;
  for (int i = 0; i < 60; ++i)
    filter.sample({0, 0, 2}, {0, 0, 1}, 10);
  assert(filter.turn({0, 0, 0}) > 1.5f);
  for (int i = 0; i < 800; ++i)
    filter.sample({0, 0, 0}, {0, 0, 1}, 10);
  assert(fabsf(filter.turn({0, 0, 0})) < 0.15f);
}

int main() {
  testTurning();
  testRightFacingMount();
  testTilt();
  solveMazes();
  testMazeRules();
  testGestures();
  puts("Tilt and maze tests passed");
}
