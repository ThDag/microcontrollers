#include "MouseMotion.h"
#include "BoardGyro.h"
#include <cassert>
#include <cstdio>

constexpr GyroRates rest = {1.5f, -1.0f, 0.5f};

static MouseMotion calibrated() {
  MouseMotion motion;
  for (unsigned i = 0; i < MouseMotion::CalibrationSamples; ++i)
    motion.calibrate(rest);
  assert(motion.ready());
  return motion;
}

static int sweep(float dps, float speed, unsigned dt) {
  MouseMotion motion = calibrated();
  int distance = 0;
  for (unsigned ms = 0; ms < 1000; ms += dt) {
    MouseDelta delta = motion.move({rest.x, rest.y, rest.z - dps}, dt, speed, 0);
    assert(delta.y == 0);
    distance += delta.x;
  }
  return distance;
}

int main() {
  MouseMotion mounted;
  for (unsigned i = 0; i < MouseMotion::CalibrationSamples; ++i)
    mounted.calibrate(BoardGyro::toControllerFrame(rest));
  auto move = [&](float x, float y, float z) {
    mounted.pause();
    return mounted.move(BoardGyro::toControllerFrame(
        GyroRates{rest.x + x, rest.y + y, rest.z + z}), 20, 1, 0);
  };
  const auto up = move(0, 60, 0), down = move(0, -60, 0);
  const auto right = move(0, 0, -60), left = move(0, 0, 60);
  const auto roll = move(60, 0, 0);
  assert(up.y < 0 && down.y > 0 && !up.x && !down.x);
  assert(right.x > 0 && left.x < 0 && !right.y && !left.y);
  assert(!roll.x && !roll.y);

  MouseMotion motion;
  for (int i = 0; i < 80; ++i)
    motion.calibrate(rest);
  motion.calibrate({rest.x, 3, rest.z});
  assert(motion.progress() == 0);
  for (int i = 0; i < 200; ++i)
    motion.calibrate({rest.x, rest.y, 15});
  assert(!motion.ready());
  assert(motion.move({0, 0, 90}, 10, 1, 0).x == 0);

  motion = calibrated();
  for (int i = 0; i < 10000; ++i) {
    float noise = (i % 21 - 10) * 0.1f;
    MouseDelta delta = motion.move({rest.x + noise, rest.y, rest.z - noise}, 10, 1, 0);
    assert(delta.x == 0 && delta.y == 0);
  }

  // Fractional counts from slow motion must survive rounding.
  int fine = sweep(3, 1, 10);
  int medium = sweep(45, 1, 10);
  assert(fine > 0 && fine < 20);
  assert(medium > 500 && medium < 800);
  assert(sweep(-45, 1, 10) == -medium);
  assert(sweep(45, 0.6f, 10) < medium && sweep(45, 1.6f, 10) > medium);
  assert(abs(sweep(45, 1, 20) - medium) < 10);

  for (int mode = 0; mode < 4; ++mode) {
    motion.pause();
    MouseDelta delta = motion.move({50, -50, rest.z}, 10, 1, mode);
    assert(delta.x == 0);
    assert((mode == 0 || mode == 3) ? delta.y < 0 : delta.y > 0);
  }
  MouseDelta fast = motion.move({500, 0, -500}, 40, 1.6f, 0);
  assert(fast.x == 127 && fast.y == -127);
  MouseDelta stale = motion.move({500, 0, -500}, 500, 1, 0);
  assert(stale.x == 0 && stale.y == 0);
  assert(motion.move(rest, 10, 1, 0).x == 0);
  printf("Motion tests passed. Counts per second at 3 and 45 deg/s: %d, %d\n",
         fine, medium);
}
