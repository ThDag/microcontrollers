#include "GameFlow.h"

void GameFlow::open(uint32_t now) {
  screen = Title;
  lastUpdate = now;
  elapsedMs = 0;
}

void GameFlow::pause() {
  if (screen == Playing)
    screen = Paused;
}

void GameFlow::finish(uint32_t now, uint32_t settleMs) {
  screen = Result;
  finishedAt = now;
  settle = settleMs;
}

GameFlow::Event GameFlow::update(const Buttons &buttons, uint32_t now, bool ready) {
  elapsedMs = now - lastUpdate > 64 ? 64 : now - lastUpdate;
  lastUpdate = now;
  if (screen == Playing || (screen == Result && settling(now)))
    return None;

  const bool go = buttons[ButtonId::RightDown].pressed;
  const bool other = buttons[ButtonId::RightUp].pressed;
  if (go && ready) {
    const bool resume = screen == Paused;
    screen = Playing;
    elapsedMs = 0;
    return resume ? None : Start;
  }
  if (!other)
    return None;
  if (screen == Title)
    return Option;
  if (screen == Result) {
    screen = Title;
    return None;
  }
  if (!ready)
    return None;
  screen = Playing;
  elapsedMs = 0;
  return Start;
}
