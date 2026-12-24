#include "Snake.h"

namespace Snake {
void Game::start(uint32_t seed, bool wrapWalls) {
  *this = {};
  random = Random(seed);
  wrap = wrapWalls;
  heading = {1, 0};
  length = 3;
  for (int i = 0; i < length; ++i)
    body[i] = {int8_t(Columns / 2 - i), Rows / 2};
  placeFood();
}

bool Game::occupied(Point p, int segments) const {
  for (int i = 0; i < segments; ++i) {
    if (body[i] == p)
      return true;
  }
  return false;
}

void Game::placeFood() {
  int skip = random.below(Capacity - length);
  for (int i = 0; i < Capacity; ++i) {
    const Point p = {int8_t(i % Columns), int8_t(i / Columns)};
    if (!occupied(p, length) && skip-- == 0) {
      food = p;
      return;
    }
  }
}

void Game::turn(Point direction) {
  const Point last = queued ? turns[queued - 1] : heading;
  // Only perpendicular turns count, so the snake cannot reverse onto itself.
  if (queued < 2 && (direction.x != 0) != (last.x != 0))
    turns[queued++] = direction;
}

uint32_t Game::intervalMs() const {
  const int faster = 5 * score();
  return faster > 155 ? 75 : 230 - faster;
}

void Game::advance() {
  if (queued) {
    heading = turns[0];
    turns[0] = turns[1];
    --queued;
  }
  int x = body[0].x + heading.x, y = body[0].y + heading.y;
  if (wrap) {
    x = (x + Columns) % Columns;
    y = (y + Rows) % Rows;
  }
  const Point head = {int8_t(x), int8_t(y)};
  const bool eats = head == food;
  // The tail moves out of the way unless the snake grows on this step.
  if (x < 0 || x >= Columns || y < 0 || y >= Rows ||
      occupied(head, eats ? length : length - 1)) {
    crashed = true;
    return;
  }
  if (eats)
    ++length;
  for (int i = length - 1; i > 0; --i)
    body[i] = body[i - 1];
  body[0] = head;
  if (!eats)
    return;
  if (length == Capacity)
    won = true;
  else
    placeFood();
}

void Game::step(uint32_t ms) {
  elapsedMs += ms;
  while (!crashed && !won && elapsedMs >= intervalMs()) {
    elapsedMs -= intervalMs();
    advance();
  }
}
}
