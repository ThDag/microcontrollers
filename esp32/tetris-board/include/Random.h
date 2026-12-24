#pragma once

#include <stdint.h>

// Small xorshift generator, so games can be replayed from a seed in tests.
class Random {
public:
  Random(uint32_t seed = 1) : state(seed ? seed : 1) {}

  int below(int limit) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return (state >> 4) % limit;
  }

private:
  uint32_t state;
};
