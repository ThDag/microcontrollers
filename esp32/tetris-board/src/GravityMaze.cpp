#include "GravityMaze.h"

namespace Maze {
// S = start, * = gem/checkpoint, O = pit, F = finish.
// Wall coordinates are intersections on the 5 by 9 tile grid.
const Level levels[] = {
    {"Zigzag", 20,
     "S...."
     "...*."
     "....."
     ".*..."
     "....."
     "....*"
     "....."
     "..O.."
     "F....",
     {{0,2,4,2}, {1,4,5,4}, {0,6,4,6}}},
    {"Chutes", 21,
     "..S.."
     "....*"
     ".O..."
     "....."
     ".*.O."
     "....."
     "..*.."
     "....."
     "....F",
     {{1,1,1,4}, {2,0,2,3}, {3,1,3,5}, {4,2,4,4}, {0,5,2,5},
      {1,7,4,7}, {4,5,4,7}, {1,7,1,9}}},
    {"Islands", 21,
     "F...."
     ".O..*"
     "....."
     "..O.."
     "*...*"
     "....."
     ".O.O."
     "....."
     "..S..",
     {{1,2,3,2}, {3,1,3,2}, {4,3,5,3}, {0,3,1,3}, {2,4,3,4},
      {2,4,2,5}, {3,4,3,6}, {1,6,2,6}, {3,6,4,6}, {1,7,1,9}}},
    {"Hairpin", 22,
     "S...*"
     "..O.."
     "....."
     "O...*"
     "....."
     "..O.."
     "....O"
     "*...."
     "....F",
     {{0,1,4,1}, {1,2,4,2}, {4,2,4,3}, {1,2,1,5}, {2,4,5,4},
      {2,4,2,6}, {2,6,4,6}, {0,7,3,7}, {1,8,5,8}}},
    {"Pinwheel", 26,
     "..*.."
     "O...."
     "...O."
     "....."
     "F.S.*"
     "....."
     ".O..."
     "....O"
     "..*..",
     {{2,0,2,3}, {2,3,4,3}, {0,4,2,4}, {3,4,5,4}, {1,6,3,6},
      {3,6,3,9}, {1,5,1,6}, {2,5,4,5}}},
    {"Sidewinder", 25,
     "....S"
     ".*.O."
     "....."
     ".O..."
     "..*.."
     "O.O.."
     "....."
     ".*..O"
     "F....",
     {{1,0,1,1}, {2,1,4,1}, {4,1,4,3}, {0,3,3,3}, {3,2,3,3},
      {1,4,4,4}, {1,4,1,6}, {3,5,3,7}, {1,7,3,7}, {2,8,5,8}}},
    {"Vault", 28,
     "*...."
     ".O..."
     "..O.."
     "....."
     ".OF.."
     "*...."
     "O...."
     ".*..."
     "..O.S",
     {{1,2,4,2}, {1,2,1,7}, {1,7,4,7}, {4,3,4,7}, {2,3,3,3},
      {2,3,2,6}, {2,6,3,6}, {3,4,3,5}}},
    {"Last Orbit", 26,
     "....*"
     ".O..S"
     "....."
     "..O.."
     "..F.."
     "....."
     "....."
     ".*..."
     "*....",
     {{1,1,3,1}, {4,1,5,1}, {4,1,4,8}, {1,8,4,8}, {1,2,1,8}, {1,3,3,3},
      {3,3,3,6}, {2,6,3,6}, {1,4,2,4}}}
};
const int levelCount = sizeof(levels) / sizeof(levels[0]);

void Run::start(int index) {
  *this = {};
  level = &levels[index];
  for (int i = 0; i < Rows * Columns; ++i)
    if (level->tiles[i] == 'S')
      checkpoint = ball = center(i);
}

void Run::collide(Wall wall) {
  // Nearest point on a segment gives round end caps, so the ball slides
  // around a corner instead of catching on an invisible square.
  constexpr float radius = 3.6f;
  float dx = ball.x - fmaxf(wall.x1 * Cell, fminf(ball.x, wall.x2 * Cell));
  float dy = ball.y - fmaxf(wall.y1 * Cell, fminf(ball.y, wall.y2 * Cell));
  float squared = dx * dx + dy * dy;
  if (squared >= radius * radius || squared == 0)
    return;
  const float distance = sqrtf(squared);
  dx /= distance;
  dy /= distance;
  ball.x += dx * (radius - distance);
  ball.y += dy * (radius - distance);
  const float normal = velocity.x * dx + velocity.y * dy;
  if (normal < 0) {
    bump = fmaxf(bump, -normal);
    velocity.x -= dx * normal * 1.22f;
    velocity.y -= dy * normal * 1.22f;
  }
}

void Run::move(Tilt tilt, bool brake, float dt) {
  const float drag = 1 + dt * (brake ? 20 : 5);
  velocity.x = (velocity.x + 400 * tilt.x * dt) / drag;
  velocity.y = (velocity.y + 400 * tilt.y * dt) / drag;
  ball.x += velocity.x * dt;
  ball.y += velocity.y * dt;
  collide({0,0,Columns,0});
  collide({0,Rows,Columns,Rows});
  collide({0,0,0,Rows});
  collide({Columns,0,Columns,Rows});
  for (Wall wall : level->walls) {
    if (wall.empty())
      break;
    collide(wall);
  }

  const int tile = int(ball.y / Cell) * Columns + int(ball.x / Cell);
  const Point p = center(tile);
  const float dx = ball.x - p.x, dy = ball.y - p.y;
  const float squared = dx * dx + dy * dy;
  const char object = level->tiles[tile];
  if (object == '*' && !collected(tile) && squared <= 25) {
    gems |= 1ULL << tile;
    ++count;
    checkpoint = p;
    sparkleMs = 320;
  } else if (object == 'O' && squared <= 12.25f) {
    ball = p;
    ++falls;
    timeMs += 3000;
    sinkingMs = 480;
  } else if (object == 'F' && unlocked() && squared <= 20.25f) {
    won = true;
  }
}

void Run::step(Tilt tilt, bool brake, uint32_t ms) {
  bump = 0;
  if (won)
    return;
  sparkleMs = sparkleMs > ms ? sparkleMs - ms : 0;
  if (sinkingMs) {
    if (ms >= sinkingMs) {
      ball = checkpoint;
      velocity = {};
      sinkingMs = 0;
    } else {
      sinkingMs -= ms;
    }
    return;
  }
  // Small substeps keep fast rolls from skipping a thin wall.
  while (ms && !sinkingMs && !won) {
    uint32_t stepMs = ms > 8 ? 8 : ms;
    move(tilt, brake, stepMs * 0.001f);
    timeMs += stepMs;
    ms -= stepMs;
  }
}
}
