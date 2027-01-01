#include "Freefall.h"
#include <initializer_list>
#include <math.h>
#include <new>
#include <string.h>

namespace Freefall {
namespace {
constexpr float Gravity = 430, MaxFall = 128, RunSpeed = 92, RunPull = 950;
constexpr float JumpSpeed = 142, StompBounce = 112, HeldBounce = 146;
constexpr int BodyHalf = 3, BodyHeight = 9;
constexpr float PlayerLine = 42;    // where on the screen the player settles
constexpr float ArenaSpeed = 70;    // the boss fight scrolls by itself
constexpr int SafeAfterHit = 1500;

constexpr Breed breeds[] = {
    //  w  h  hp gems score spiky  armored
    {5, 3, 1, 2, 10, false, false},   // Grub
    {5, 3, 1, 2, 15, false, false},   // Bat
    {5, 5, 3, 4, 25, true, false},    // Urchin
    {5, 4, 1, 3, 20, false, true},    // Shell
    {5, 5, 2, 3, 20, false, false},   // Puff
    {4, 4, 2, 3, 25, false, false},   // Spitter
    {5, 4, 2, 4, 30, false, false},   // Wasp
    {5, 5, 99, 0, 0, true, true},     // Ghost
};

float clamp(float v, float low, float high) { return fminf(high, fmaxf(low, v)); }
float toward(float v, float goal, float step) {
  return v < goal ? fminf(goal, v + step) : fmaxf(goal, v - step);
}
int rowOf(float y) { return static_cast<int>(floorf(y / Cell)); }
int columnOf(float x) { return static_cast<int>(floorf((x - Left) / Cell)); }
int columnX(int column) { return Left + column * Cell + Cell / 2; }
}

const Breed &breed(Kind kind) { return breeds[static_cast<int>(kind)]; }

const Gun guns[1 + GunPerks] = {
    // ammo extra delay kick damage bite
    {8, 3, 120, 32, 1, 2},  // the boots you start with
    {7, 2, 230, 78, 1, 3},  // Scatter, three at once
    {4, 1, 340, 105, 5, 3}, // Laser, through everything
    {18, 6, 56, 15, 1, 1},  // Rapid
    {5, 2, 360, 105, 3, 6}, // Rocket, and the blast
};

const Piece pieces[] = {
    {0, "......."
        ".f....."
        "......."
        "......."
        ".....f."
        "......."
        "......."
        "..f...."},
    {0, ".w....."
        "###...."
        "......."
        "......."
        ".....w."
        "....###"
        "......."
        "......."
        ".w..f.."
        "---...."},
    {0, "...f..."
        "......."
        "..*w*.."
        "..###.."
        "..###.."
        "......."
        "#.....#"
        "#..f..#"
        "#.....#"},
    {0, "--....."
        "......."
        "..f...."
        "...---."
        "......."
        ".w....."
        "---...."
        "......."
        ".....f."
        "......."},
    {0, "......."
        "...f..."
        "......."
        "#BBGBB#"
        "......."
        "......."
        ".....f."},
    {0, "......."
        "##...##"
        "#G...G#"
        "#G.f.G#"
        "##...##"
        "......."},
    {0, "......."
        "...*..."
        "..*.*.."
        ".*.f.*."
        "..*.*.."
        "...*..."
        "......."},
    {0, "#......"
        "##....."
        "###..f."
        "##....."
        "#......"
        "......."
        "...w..."
        "...####"
        "....###"
        ".....##"
        "......."},
    {0, "..w...."
        "BBBBB.."
        "......."
        "......."
        "....f.."
        "......."
        "..w..w."
        "..BBGBB"
        "......."},
    {1, "......."
        "....f.."
        "......."
        "#^^...."
        "####..."
        "......."
        "......f"
        "......."
        "...^^.."
        "..####."
        "......."},
    {1, "##...##"
        "##...##"
        "#..f..#"
        "##...##"
        "##....#"
        "#..f..#"
        "##...##"},
    {1, "f......"
        "......."
        "......f"
        "......."
        "f......"
        "......."
        "......f"},
    {2, "...#..."
        "...#..."
        ".f.#.f."
        "...#..."
        ".*.#.*."
        "...^..."
        "...#..."
        "......."
        "......."},
    {2, "#^...^#"
        "##...##"
        "##...##"
        "......."
        "..f.f.."
        "......."},
    {3, "......."
        ".f...f."
        "......."
        "~~~..~~"
        "......."
        "..w...."
        "~~~~~.."
        "......."},
    {3, "s......"
        "......."
        "......."
        "......s"
        "......."
        "..---.."
        "......."
        "s......"
        "......."},
    {3, "~~~~~~~"
        "......."
        "...f..."
        "......."
        ".w...w."
        "~~~..~~"
        "......."},
    {4, "s.....s"
        "......."
        "...f..."
        "......."
        "#.....#"
        "##GBG##"
        "......."},
    {4, "..w...."
        "#####.."
        "......."
        "..f...."
        "......."
        "....w.."
        "..#####"
        "......."
        "......."},
    {5, "^^...^^"
        "##...##"
        "#G...G#"
        "#.....#"
        "...f..."
        "......."
        "......."},
    {6, "F......"
        "......."
        "......."
        "......F"
        "......."
        "......."
        "F......"
        "......."},
    {6, "......."
        "F..f..."
        "......."
        "....---"
        "......."
        "...f..F"
        "......."
        "---...."
        "......."},
    {7, "F.....F"
        "......."
        "..f.f.."
        "......."
        "......."
        "..~~~.."
        "......."
        "F.....F"
        "......."},
    {7, "#s....."
        "##....."
        "......."
        "...f..F"
        "......."
        ".....s#"
        ".....##"
        "......."},
    {9, ".f...f."
        "......."
        "...f..."
        "......."
        ".f...f."
        "......."
        "......."},
    {9, "s.....s"
        "#.....#"
        "...f..."
        "......."
        "^^...^^"
        "##...##"
        "#.....#"
        "s..f..."
        "......."},
    {10, "f.....f"
         "......."
         "F..*..."
         "......."
         "f..*..f"
         "......."
         "...*..F"
         "......."},
};
const int pieceCount = sizeof(pieces) / sizeof(pieces[0]);

// ---- The well ----

void Game::tell(Event::Type type, float ex, float ey, int value) {
  events[eventTotal++ % EventCount] = {type, static_cast<int16_t>(lroundf(ex)),
                                       static_cast<int16_t>(lroundf(ey)),
                                       static_cast<int16_t>(value)};
}

Tile Game::at(int row, int column) const {
  if (column < 0 || column >= Columns)
    return Tile::Rock;
  if (row < 0 || row >= nextRow || row < nextRow - RowsKept)
    return Tile::Empty;
  return static_cast<Tile>(cells[row % RowsKept][column]);
}

void Game::set(int row, int column, Tile tile) {
  if (row >= 0 && row < nextRow && row >= nextRow - RowsKept && column >= 0 && column < Columns)
    cells[row % RowsKept][column] = static_cast<uint8_t>(tile);
}

int Game::jet(int row) const {
  const uint32_t t = (clockMs + row * 410) % 2700;
  return t < 1450 ? 0 : t < 1950 ? 1 : 2;
}

float Game::progress() const {
  return level == BossLevel ? 0 : clamp(deepest / (lastRow * Cell), 0, 1);
}

Foe *Game::spawn(Kind kind, float fx, float fy) {
  for (Foe &foe : foes) {
    if (foe.on)
      continue;
    foe = {};
    foe.on = true;
    foe.kind = kind;
    foe.side = dice.below(2) ? 1 : -1;
    // Later rounds through the well are tougher, except for what dies in one.
    foe.hp = breed(kind).hp + (breed(kind).hp > 1 ? loop : 0);
    foe.x = fx;
    foe.y = fy;
    foe.timer = kind == Kind::Ghost ? 0 : dice.below(1000);
    return &foe;
  }
  return nullptr;
}

void Game::populate(char mark, int row, int column) {
  // Early levels leave some places empty.
  if (dice.below(100) >= 56 + 5 * level + 15 * loop)
    return;
  const int roll = dice.below(100);
  Kind kind;
  if (mark == 'w') {
    kind = level >= 2 && roll < 25 + 2 * level ? Kind::Shell : Kind::Grub;
  } else if (mark == 's') {
    kind = Kind::Spitter;
  } else if (level == 0) {
    kind = roll < 75 ? Kind::Bat : Kind::Puff;
  } else if (area() < 2) {
    kind = roll < 45 ? Kind::Bat : roll < 80 - 3 * level ? Kind::Puff : Kind::Urchin;
  } else {
    kind = roll < 30 ? Kind::Bat : roll < 52 ? Kind::Puff : roll < 76 ? Kind::Wasp : Kind::Urchin;
  }
  const Breed &b = breed(kind);
  const float bottom = (row + 1) * Cell;
  Foe *foe = spawn(kind, columnX(column), mark == 'w' ? bottom - b.halfHeight : bottom - Cell / 2);
  if (foe && kind == Kind::Spitter) { // sits against the nearer wall
    foe->side = column < Columns / 2 ? 1 : -1;
    foe->timer = 500 + dice.below(700);
  }
}

void Game::writeRow() {
  uint8_t *cell = cells[nextRow % RowsKept];
  memset(cell, 0, Columns);
  const int row = nextRow++;

  if (level == BossLevel) { // now and then something to stand on
    if (row % 13 == 12) {
      const int first = dice.below(Columns - 1);
      cell[first] = cell[first + 1] = static_cast<uint8_t>(Tile::Ledge);
    }
    return;
  }
  if (row < 14 || row >= lastRow - 3)
    return;
  if (gapRows > 0) { // somebody may be flying between two pieces
    --gapRows;
    if (dice.below(100) < 14 + 3 * level)
      populate('f', row, 1 + dice.below(Columns - 2));
    return;
  }
  if (!piece) {
    int pick;
    do {
      pick = dice.below(pieceCount);
    } while (pieces[pick].from > level + loop * BossLevel || pick == recent[0] || pick == recent[1]);
    recent[1] = recent[0];
    recent[0] = pick;
    piece = &pieces[pick];
    pieceRow = 0;
    mirrored = dice.below(2);
  }
  for (int i = 0; i < Columns; ++i) {
    const int column = mirrored ? Columns - 1 - i : i;
    const char mark = piece->rows[pieceRow * Columns + i];
    Tile tile = Tile::Empty;
    switch (mark) {
      case '#': tile = Tile::Rock; break;
      case 'B': tile = Tile::Brick; break;
      case 'G': tile = Tile::Ore; break;
      case '-': tile = Tile::Ledge; break;
      case '~': tile = Tile::Crumble; break;
      case '^': tile = Tile::Spikes; break;
      case 'F': tile = column == 0 ? Tile::JetLeft : Tile::JetRight; break;
      case '*': dropGem(columnX(column), row * Cell + Cell / 2, false); break;
      case '.': break;
      default: populate(mark, row, column);
    }
    cell[column] = static_cast<uint8_t>(tile);
  }
  if (!piece->rows[++pieceRow * Columns]) {
    piece = nullptr;
    gapRows = 1 + dice.below(level < 2 ? 3 : 2);
  }
}

void Game::extend() {
  while (nextRow * Cell < camera + ViewHeight + 24)
    writeRow();
}

bool Game::blocked(float px, float py) const { return solid(at(rowOf(py), columnOf(px))); }

void Game::breakTile(int row, int column) {
  const Tile tile = at(row, column);
  if (!breakable(tile))
    return;
  set(row, column, Tile::Empty);
  const float cx = columnX(column), cy = row * Cell + Cell / 2;
  tell(Event::Break, cx, cy);
  if (tile == Tile::Ore)
    for (int i = 0; i < 4; ++i)
      dropGem(cx, cy, true);
}

// Takes the neighbors along, for a hole that is easy to fit through.
void Game::smash(int row, int column) {
  if (!breakable(at(row, column)))
    return;
  for (int i = -1; i <= 1; ++i)
    breakTile(row, column + i);
}

void Game::crumble(int row, int column) {
  Crumbling *open = nullptr;
  for (Crumbling &c : crumbling) {
    if (c.ms <= 0)
      open = &c;
    else if (c.row == row && c.column == column)
      return;
  }
  if (open)
    *open = {row, static_cast<int8_t>(column), 380};
}

void Game::stepTiles(uint32_t ms) {
  for (Crumbling &f : crumbling) {
    if (f.ms <= 0)
      continue;
    f.ms -= ms;
    if (f.ms <= 0 && at(f.row, f.column) == Tile::Crumble) {
      set(f.row, f.column, Tile::Empty);
      tell(Event::Break, columnX(f.column), f.row * Cell + 2);
    }
  }
}

// ---- Gems and score ----

void Game::dropGem(float gx, float gy, bool loose) {
  for (Gem &gem : gems) {
    if (gem.on)
      continue;
    gem.on = true;
    gem.loose = loose;
    gem.life = 4200;
    gem.x = gx;
    gem.y = gy;
    gem.vx = loose ? dice.below(121) - 60 : 0;
    gem.vy = loose ? dice.below(90) - 50 : 0;
    return;
  }
}

void Game::addGems(int count) {
  score += 5 * count;
  bank += count;
  while (bank >= GemsPerHeart) {
    bank -= GemsPerHeart;
    if (hearts < maxHearts)
      ++hearts;
    else
      score += 250;
    tell(Event::Healed, x, y - 12, hearts);
  }
}

void Game::stepGems(float dt, uint32_t ms) {
  const float reach = has(Perk::Magnet) ? 52 : 15;
  for (Gem &gem : gems) {
    if (!gem.on)
      continue;
    const float dx = x - gem.x, dy = y - 5 - gem.y;
    const float away = sqrtf(dx * dx + dy * dy);
    if (away < 7) {
      gem.on = false;
      addGems(1);
      tell(Event::GemTaken, gem.x, gem.y);
      continue;
    }
    if (away < reach) {
      const float pull = 190 * dt / away;
      gem.x += dx * pull;
      gem.y += dy * pull + fmaxf(0, vy) * dt;
      continue;
    }
    if (gem.loose) {
      gem.life -= ms;
      gem.vy = fminf(95, gem.vy + 260 * dt);
      const float nx = gem.x + gem.vx * dt, ny = gem.y + gem.vy * dt;
      if (blocked(nx, gem.y))
        gem.vx = -gem.vx * 0.6f;
      else
        gem.x = nx;
      const Tile below = at(rowOf(ny + 2), columnOf(gem.x));
      if (gem.vy > 0 && (solid(below) || (thin(below) && rowOf(gem.y + 2) < rowOf(ny + 2)))) {
        gem.vy = gem.vy > 40 ? -gem.vy * 0.45f : 0;
        gem.vx *= 0.7f;
      } else if (gem.vy < 0 && blocked(gem.x, ny)) {
        gem.vy = 0;
      } else {
        gem.y = ny;
      }
    }
    if (gem.life <= 0 || gem.y < camera - 30 || gem.y > camera + ViewHeight + 60)
      gem.on = false;
  }
}

// ---- Fighting ----

void Game::shoot(Shot::Type type, float sx, float sy, float svx, float svy, int life, int amount) {
  for (Shot &shot : shots) {
    if (shot.on)
      continue;
    shot = {true, type, static_cast<uint8_t>(amount), static_cast<int16_t>(life), sx, sy, svx, svy};
    return;
  }
}

const Gun &Game::gun() const { return guns[carrying]; }
int Game::maxAmmo() const {
  return gun().ammo + owned[static_cast<int>(Perk::Ammo)] * gun().extra;
}

void Game::beam(float bx, float by) {
  float end = by;
  while (end < camera + ViewHeight && !(solid(at(rowOf(end), columnOf(bx))) &&
                                        !breakable(at(rowOf(end), columnOf(bx))))) {
    smash(rowOf(end), columnOf(bx));
    end += 4;
  }
  for (Foe &foe : foes) {
    const Breed &b = breed(foe.kind);
    if (foe.on && fabsf(foe.x - bx) < b.halfWidth + 3 && foe.y + b.halfHeight > by && foe.y < end)
      damage(foe, gun().damage);
  }
  if (boss.state != Boss::Away && fabsf(bx - 32) < 12)
    hitBoss(gun().bite);
  tell(Event::Beam, bx, by, end - by);
}

void Game::fire() {
  --ammo;
  fireWait = gun().delayMs;
  if (vy > -gun().kick)
    vy = -gun().kick;
  rising = false;
  const float muzzle = y + 1;
  const int amount = gun().damage;
  switch (carrying) {
    case 1:
      for (int i = -1; i <= 1; ++i)
        shoot(Shot::Bullet, x + i * 2, muzzle, i * 95, 250, 330, amount);
      break;
    case 2: beam(x, muzzle); break;
    case 3: shoot(Shot::Bullet, x, muzzle, dice.below(41) - 20, 300, 360, amount); break;
    case 4: shoot(Shot::Rocket, x, muzzle, 0, 190, 700, amount); break;
    default: shoot(Shot::Bullet, x, muzzle, 0, 290, 380, amount);
  }
  for (int i = 0; i < owned[static_cast<int>(Perk::Drone)]; ++i)
    shoot(Shot::Helper, i ? 2 * x - droneX : droneX, droneY + 3, 0, 270, 380, 1);
  tell(Event::Fire, x, muzzle, carrying);
}

void Game::damage(Foe &foe, int amount) {
  if (breed(foe.kind).armored && amount < 5) {
    tell(Event::Ping, foe.x, foe.y - breed(foe.kind).halfHeight);
    return;
  }
  foe.hp -= amount;
  foe.flash = 70;
  if (foe.hp <= 0)
    kill(foe, false);
}

void Game::kill(Foe &foe, bool stomped) {
  const Breed &b = breed(foe.kind);
  foe.on = false; // first, so that a blast does not count it again
  ++kills;
  ++levelKills;
  ++combo;
  if (combo > bestCombo)
    bestCombo = combo;
  if (combo > levelCombo)
    levelCombo = combo;
  score += b.score + 2 * (combo < 40 ? combo : 40);
  for (int i = 0; i < b.gems; ++i)
    dropGem(foe.x, foe.y, true);
  tell(stomped ? Event::Stomp : Event::Kill, foe.x, foe.y, combo);
  if (has(Perk::Leech) && ++leech >= 14) {
    leech = 0;
    if (hearts < maxHearts) {
      ++hearts;
      tell(Event::Healed, x, y - 12, hearts);
    }
  }
  if (has(Perk::Sparks))
    for (int i = 0; i < 4; ++i)
      shoot(Shot::Spark, foe.x, foe.y, i % 2 ? 130 : -130, i / 2 ? 130 : -130, 190, 1);
  if (stomped && has(Perk::Bombs))
    explode(foe.x, foe.y, 21, 2);
}

void Game::explode(float ex, float ey, float radius, int amount) {
  tell(Event::Boom, ex, ey, radius);
  for (Foe &foe : foes) {
    const float dx = foe.x - ex, dy = foe.y - ey;
    const float r = radius + breed(foe.kind).halfHeight;
    if (foe.on && foe.kind != Kind::Ghost && dx * dx + dy * dy < r * r)
      damage(foe, amount + (breed(foe.kind).armored ? 5 : 0));
  }
  for (int row = rowOf(ey - radius); row <= rowOf(ey + radius); ++row)
    for (int column = columnOf(ex - radius); column <= columnOf(ex + radius); ++column)
      breakTile(row, column);
}

void Game::hurt() {
  if (safeMs > 0 || phase != Falling)
    return;
  safeMs = SafeAfterHit;
  if (shield) {
    shield = false;
    freezeMs = 60;
    tell(Event::Blocked, x, y - 5);
    return;
  }
  --hearts;
  freezeMs = 130;
  tell(Event::Hurt, x, y - 5, hearts);
  if (hearts > 0)
    return;
  if (has(Perk::Phoenix)) {
    owned[static_cast<int>(Perk::Phoenix)] = 0;
    hearts = 2;
    safeMs = 2600;
    vy = -HeldBounce;
    ammo = maxAmmo();
    tell(Event::Revived, x, y - 5);
    explode(x, y, 48, 4);
    return;
  }
  phase = Dying;
  phaseMs = 0;
  freezeMs = 260;
  vy = -120;
  tell(Event::Died, x, y - 5);
}

void Game::touchFoes(float feetBefore) {
  for (Foe &foe : foes) {
    const Breed &b = breed(foe.kind);
    if (!foe.on || fabsf(foe.x - x) >= b.halfWidth + BodyHalf || y <= foe.y - b.halfHeight ||
        y - BodyHeight >= foe.y + b.halfHeight)
      continue;
    const bool above = !grounded && vy > 0 && feetBefore <= foe.y + 2;
    if (above && (!b.spiky || (has(Perk::Iron) && foe.kind != Kind::Ghost))) {
      vy = -(trigger || pressMs > 0 ? HeldBounce : StompBounce);
      if (foe.kind == Kind::Puff)
        vy *= 1.2f;
      rising = false;
      airJump = true;
      ammo = maxAmmo();
      freezeMs = 45;
      kill(foe, true);
    } else if (safeMs <= 0) {
      if (foe.kind == Kind::Ghost) { // it takes one bite and is gone
        foe.on = false;
        tell(Event::Impact, foe.x, foe.y);
      }
      hurt();
      if (phase != Falling)
        return;
      vx = foe.x > x ? -RunSpeed : RunSpeed;
      if (above)
        vy = -StompBounce;
    }
  }
}

// ---- The player ----

void Game::jump(float speed) {
  vy = -speed;
  grounded = false;
  rising = true;
  pressMs = coyoteMs = 0;
  trigger = false; // fire only after letting go
  tell(Event::Jump, x, y);
}

void Game::land() {
  if (vy > 60)
    tell(Event::Land, x, y);
  ammo = maxAmmo();
  airJump = true;
  if (combo >= 4) {
    const int paid = combo * 3 / 2;
    addGems(paid);
    tell(Event::ComboPaid, x, y - 14, combo);
  }
  combo = 0;
}

void Game::movePlayer(const Input &in, float dt, uint32_t ms) {
  if (in.pressed)
    pressMs = 110;
  if (!in.fire) {
    trigger = false;
    if (rising && vy < -50)
      vy = -50; // a short press is a short hop
    rising = false;
  }
  if (pressMs > 0 && (grounded || coyoteMs > 0)) {
    jump(JumpSpeed);
  } else if (!grounded) {
    if (in.pressed) {
      trigger = true;
      if (!ammo) {
        if (has(Perk::Jump) && airJump) {
          airJump = false;
          jump(JumpSpeed);
        } else {
          tell(Event::Empty, x, y);
        }
      }
    }
    if (trigger && in.fire && ammo > 0 && fireWait <= 0) {
      pressMs = 0;
      fire();
    }
  }
  pressMs -= ms;
  coyoteMs -= ms;
  fireWait -= ms;

  const float steer = clamp(in.steer * 1.2f, -1, 1);
  if (fabsf(steer) > 0.1f)
    facing = steer > 0 ? 1 : -1;
  vx = toward(vx, steer * RunSpeed, RunPull * dt);
  x = clamp(x + vx * dt, Left + BodyHalf, Right - BodyHalf);
  for (float height : {1.0f, 5.0f, BodyHeight - 1.0f}) {
    if (blocked(x + BodyHalf, y - height))
      x = Left + columnOf(x + BodyHalf) * Cell - BodyHalf;
    else if (blocked(x - BodyHalf, y - height))
      x = Left + (columnOf(x - BodyHalf) + 1) * Cell + BodyHalf + 0.01f;
  }

  vy = fminf(MaxFall, vy + Gravity * dt);
  const float before = y;
  y += vy * dt;
  const bool stood = grounded;
  grounded = false;
  if (vy < 0) {
    const int row = rowOf(y - BodyHeight);
    for (float side : {-2.0f, 2.0f}) {
      const int column = columnOf(x + side);
      if (!solid(at(row, column)))
        continue;
      if (breakable(at(row, column))) {
        smash(row, column);
        vy *= 0.4f;
      } else {
        y = (row + 1) * Cell + BodyHeight;
        vy = 0;
      }
    }
  } else {
    const int row = rowOf(y);
    for (float side : {-2.0f, 2.0f}) {
      const int column = columnOf(x + side);
      const Tile tile = at(row, column);
      if (!solid(tile) && !(thin(tile) && before <= row * Cell + 0.01f))
        continue;
      // Spikes stand in the cell above the rock they grow from.
      if (at(row - 1, column) == Tile::Spikes && !has(Perk::Iron)) {
        y = row * Cell - 1;
        hurt();
        if (phase == Falling)
          vy = -115;
        return;
      }
      y = row * Cell;
      if (!stood)
        land();
      grounded = true;
      vy = 0;
      coyoteMs = 80;
      if (tile == Tile::Crumble)
        crumble(row, column);
    }
  }
}

void Game::play(const Input &in, uint32_t ms) {
  const float dt = ms * 0.001f;
  levelMs += ms;
  safeMs -= safeMs > 0 ? static_cast<int32_t>(ms) : 0;
  const float feetBefore = y;
  movePlayer(in, dt, ms);
  if (phase != Falling)
    return;
  touchFoes(feetBefore);
  stepShots(dt, ms);
  stepFoes(dt, ms);
  stepGems(dt, ms);
  stepTiles(ms);
  if (boss.state != Boss::Away)
    stepBoss(dt, ms);

  // Flames reach three cells out from the wall.
  const int row = rowOf(y - 4);
  if (jet(row) == 2 && ((at(row, 0) == Tile::JetLeft && x < Left + 3 * Cell) ||
                        (at(row, Columns - 1) == Tile::JetRight && x > Right - 3 * Cell)))
    hurt();

  droneX += (x - facing * 11 - droneX) * fminf(1, 7 * dt);
  droneY += (y - 11 - droneY) * fminf(1, 11 * dt);

  if (level == BossLevel) {
    camera += ArenaSpeed * dt;
    if (y < camera + 20) { // riding a ledge off the top
      y = camera + 20;
      if (vy < ArenaSpeed)
        vy = ArenaSpeed;
      grounded = false;
    }
  } else {
    // Leads by the fall speed, so that a fast fall shows as much ahead.
    camera += (y - PlayerLine + vy * 0.11f - camera) * fminf(1, 9 * dt);
    camera = fmaxf(camera, y - 76);
  }
  extend();

  // Something comes for those who wait.
  stallMs += ms;
  if (y > deepest) {
    if (rowOf(y) / 4 != rowOf(deepest) / 4)
      stallMs = 0;
    deepest = y;
    while (deepest - paidDepth >= Cell) {
      paidDepth += Cell;
      ++score;
    }
  }
  if (stallMs > 6000 && level != BossLevel) {
    stallMs = 0;
    bool haunted = false;
    for (const Foe &foe : foes)
      haunted |= foe.on && foe.kind == Kind::Ghost;
    if (!haunted && spawn(Kind::Ghost, 64 - x, camera - 10))
      tell(Event::Roar, 32, camera);
  }

  if (level != BossLevel && y > lastRow * Cell && phase == Falling) {
    score += 50 * (level + 1 + loop * BossLevel);
    if (combo >= 4)
      addGems(combo * 3 / 2);
    combo = 0;
    makeOffers();
    phase = Choosing;
    phaseMs = 0;
  }
}

// ---- Monsters ----

void Game::stepFoes(float dt, uint32_t ms) {
  const float quick = 1 + 0.05f * area() + 0.12f * loop;
  const float drift = level == BossLevel ? ArenaSpeed : 0; // flyers keep up with the fall
  for (Foe &foe : foes) {
    if (!foe.on)
      continue;
    const Breed &b = breed(foe.kind);
    if (foe.y < camera - 36 || foe.y > camera + ViewHeight + 90) {
      foe.on = foe.kind == Kind::Ghost && foe.y > camera - 90;
      if (!foe.on)
        continue;
    }
    foe.flash = foe.flash > ms ? foe.flash - ms : 0;
    foe.timer += ms;
    const float dx = x - foe.x, dy = y - 4 - foe.y;
    const float away = fmaxf(1, sqrtf(dx * dx + dy * dy));
    const float t = foe.timer * 0.001f;
    float wantX = 0, wantY = 0, pull = 400;
    bool walks = false;
    switch (foe.kind) {
      case Kind::Grub:
      case Kind::Shell:
        walks = true;
        break;
      case Kind::Bat:
        if (!foe.mode && dy > -78)
          foe.mode = 1;
        if (foe.mode) {
          wantX = dx / away * 30 * quick;
          wantY = dy / away * 24 * quick + 16 * sinf(t * 9);
          pull = 130;
        }
        break;
      case Kind::Urchin:
        wantY = 9 * sinf(t * 2.6f);
        wantX = area() ? 12 * quick * foe.side : 0;
        break;
      case Kind::Puff:
        wantY = -8 - 20 * fmaxf(0, sinf(t * 4));
        wantX = 9 * cosf(t * 1.7f);
        break;
      case Kind::Spitter:
        if (foe.y > camera + 8 && foe.y < camera + ViewHeight - 6) {
          if (foe.timer > 2100 / quick) {
            foe.timer = 0;
            shoot(Shot::Spit, foe.x + foe.side * 5, foe.y, dx / away * 58 * quick,
                  dy / away * 58 * quick, 2600, 1);
          }
        } else if (foe.timer > 1200) {
          foe.timer = 1200;
        }
        break;
      case Kind::Wasp:
        if (foe.mode == 0) {
          wantY = 12 * sinf(t * 6);
          wantX = 10 * sinf(t * 2);
          if (away < 62 && dy > -58 && foe.timer > 500) {
            foe.mode = 1;
            foe.timer = 0;
          }
        } else if (foe.mode == 1) { // holds still before it charges
          foe.side = dx > 0 ? 1 : -1;
          if (foe.timer > 430) {
            foe.mode = 2;
            foe.timer = 0;
            foe.vx = dx / away * 135 * quick;
            foe.vy = dy / away * 135 * quick;
          }
        } else if (foe.mode == 2) {
          wantX = foe.vx;
          wantY = foe.vy;
          if (foe.timer > 430)
            foe.mode = 3;
        } else if (foe.timer > 1300) {
          foe.mode = 0;
          foe.timer = 0;
        }
        break;
      case Kind::Ghost: {
        const float speed = fminf(64, 24 + 6 * t);
        wantX = dx / away * speed;
        wantY = dy / away * speed;
        break;
      }
      default: break;
    }

    if (walks) {
      const Tile below = at(rowOf(foe.y + b.halfHeight + 1), columnOf(foe.x));
      if (!solid(below) && !thin(below)) {
        foe.vy = fminf(120, foe.vy + Gravity * dt);
        foe.y += foe.vy * dt;
        continue;
      }
      foe.y = rowOf(foe.y + b.halfHeight + 1) * Cell - b.halfHeight;
      foe.vy = 0;
      const float ahead = foe.x + foe.side * (b.halfWidth + 1);
      const Tile step = at(rowOf(foe.y + b.halfHeight + 1), columnOf(ahead));
      if (blocked(ahead, foe.y) || (!solid(step) && !thin(step)) ||
          at(rowOf(foe.y), columnOf(ahead)) == Tile::Spikes)
        foe.side = -foe.side;
      else
        foe.x += foe.side * (foe.kind == Kind::Shell ? 9 : 14) * quick * dt;
      continue;
    }
    if (foe.kind == Kind::Spitter)
      continue;
    foe.vx = toward(foe.vx, wantX, pull * dt);
    foe.vy = toward(foe.vy, wantY, pull * dt);
    const float nx = foe.x + foe.vx * dt, ny = foe.y + (foe.vy + drift) * dt;
    const bool ghost = foe.kind == Kind::Ghost;
    if (ghost || (!blocked(nx + copysignf(b.halfWidth, foe.vx), foe.y) &&
                  nx > Left + b.halfWidth && nx < Right - b.halfWidth)) {
      foe.x = nx;
    } else {
      foe.vx = 0;
      if (foe.kind == Kind::Urchin)
        foe.side = -foe.side;
    }
    if (ghost || !blocked(foe.x, ny + copysignf(b.halfHeight, foe.vy + drift)))
      foe.y = ny;
    else
      foe.vy = 0;
    if (foe.kind != Kind::Wasp && foe.kind != Kind::Urchin && fabsf(dx) > 3)
      foe.side = dx > 0 ? 1 : -1;
  }
}

void Game::stepShots(float dt, uint32_t ms) {
  for (Shot &shot : shots) {
    if (!shot.on)
      continue;
    shot.life -= ms;
    shot.x += shot.vx * dt;
    shot.y += shot.vy * dt;
    if (shot.life <= 0 || shot.y > camera + ViewHeight + 8 || shot.y < camera - 20) {
      shot.on = false;
      continue;
    }
    const int row = rowOf(shot.y), column = columnOf(shot.x);
    if (shot.type != Shot::Spine && solid(at(row, column))) {
      shot.on = false;
      if (!shot.hostile())
        smash(row, column);
      if (shot.type == Shot::Rocket)
        explode(shot.x, shot.y - 2, 21, shot.damage);
      else
        tell(Event::Impact, shot.x, shot.y);
      continue;
    }
    if (shot.hostile()) {
      const int reach = shot.type == Shot::Spine ? 5 : 4;
      if (fabsf(shot.x - x) < reach && shot.y > y - BodyHeight - 1 && shot.y < y + 1 &&
          safeMs <= 0) {
        shot.on = shot.type == Shot::Spine;
        hurt();
        if (phase != Falling)
          return;
      }
      continue;
    }
    if (boss.state != Boss::Away && shot.y > bossTop() + (boss.jaws > 0.5f ? 9 : 1)) {
      shot.on = false;
      if (shot.type == Shot::Rocket)
        tell(Event::Boom, shot.x, shot.y, 15);
      if (fabsf(shot.x - 32) < 12)
        hitBoss(shot.type == Shot::Spark || shot.type == Shot::Helper ? 1 : gun().bite);
      else
        tell(Event::Ping, shot.x, shot.y);
      continue;
    }
    for (Foe &foe : foes) {
      const Breed &b = breed(foe.kind);
      if (!foe.on || foe.kind == Kind::Ghost || fabsf(foe.x - shot.x) > b.halfWidth + 1.5f ||
          fabsf(foe.y - shot.y) > b.halfHeight + 2)
        continue;
      shot.on = false;
      if (shot.type == Shot::Rocket)
        explode(shot.x, shot.y, 21, shot.damage);
      else
        damage(foe, shot.damage);
      break;
    }
  }
}

// ---- The thing at the bottom ----

void Game::hitBoss(int amount) {
  if (boss.state == Boss::Dying || boss.state == Boss::Enter)
    return;
  if (boss.jaws < 0.5f) {
    tell(Event::Ping, 32, bossTop());
    return;
  }
  boss.hp -= amount;
  boss.flash = 70;
  score += 5 * amount;
  tell(Event::CoreHit, 32, bossTop() + 9, amount);
  if (boss.hp > 0)
    return;
  boss.state = Boss::Dying;
  boss.timer = 0;
  score += 2000 * (loop + 1);
  for (Foe &foe : foes)
    if (foe.on)
      kill(foe, false);
  for (Shot &shot : shots)
    shot.on = false;
}

void Game::stepBoss(float dt, uint32_t ms) {
  Boss &b = boss;
  const bool angry = b.hp * 2 < b.maxHp;
  const auto become = [&b](Boss::State next) {
    b.state = next;
    b.timer = 0;
  };
  const int32_t before = b.timer;
  b.timer += ms;
  b.flash = b.flash > ms ? b.flash - ms : 0;
  float open = 0, rise = 0, speed = 90;
  switch (b.state) {
    case Boss::Enter:
      rise = b.timer < 900 ? -30 : 0;
      speed = 30;
      if (before < 900 && b.timer >= 900)
        tell(Event::Roar, 32, bossTop());
      if (b.timer > 2300)
        become(Boss::Spit);
      break;
    case Boss::Idle:
      if (b.timer > (angry ? 350 : 800)) {
        // Always food for the boots first, then one of two attacks.
        ++b.volley;
        if (b.volley % 2) {
          if (dice.below(2)) {
            become(Boss::Aim);
          } else {
            become(Boss::Warn);
            b.lanes = angry ? 15 & ~(1 << dice.below(4)) : 1 << dice.below(4);
            if (!angry)
              b.lanes |= b.lanes << 2 | b.lanes >> 2;
          }
        } else {
          become(Boss::Spit);
        }
      }
      break;
    case Boss::Spit: {
      open = 1;
      const int count = angry ? 4 : 3;
      for (int i = 0; i < count; ++i) {
        const int32_t when = 450 + i * 420;
        if (before < when && b.timer >= when) {
          Foe *foe = spawn(i == 1 ? Kind::Puff : Kind::Bat, 32, bossTop() + 4);
          if (foe) {
            foe->mode = 1;
            foe->vx = (i % 2 ? 60 : -60) + dice.below(41) - 20;
            foe->vy = -95;
          }
        }
      }
      if (angry && before < 1500 && b.timer >= 1500) { // and three shots, spread around the player
        const float dx = x - 32, dy = y - 5 - bossTop(), away = fmaxf(1, sqrtf(dx * dx + dy * dy));
        for (int i = -1; i <= 1; ++i)
          shoot(Shot::Spit, 32, bossTop() + 4, dx / away * 60 + i * 26,
                dy / away * 60 + ArenaSpeed, 2600, 1);
      }
      if (b.timer > 2600)
        become(Boss::Idle);
      break;
    }
    case Boss::Aim: // the mouth gapes before it comes up
      open = 1;
      rise = b.timer / 60 % 2 ? 3 : 0;
      speed = 200;
      if (b.timer > (angry ? 620 : 800)) {
        become(Boss::Lunge);
        tell(Event::Roar, 32, bossTop());
      }
      break;
    case Boss::Lunge:
      open = b.timer < 520;
      rise = 74; // only the top of the screen is out of reach
      speed = 190;
      if (b.timer > 720)
        become(Boss::Sink);
      break;
    case Boss::Sink:
      speed = 75;
      if (b.rise <= 0)
        become(Boss::Idle);
      break;
    case Boss::Warn:
      if (b.timer > (angry ? 700 : 850)) {
        become(Boss::Spines);
        for (int i = 0; i < 4; ++i)
          if (b.lanes & (1 << i))
            for (int j = -1; j <= 1; ++j)
              shoot(Shot::Spine, Left + 7 + i * 14 + j * 4, bossTop() + 6 + 4 * (j & 1),
                    0, -115, 2000, 1);
      }
      break;
    case Boss::Spines:
      if (b.timer > 700)
        become(Boss::Idle);
      break;
    case Boss::Dying:
      open = 1;
      rise = -34 * fminf(1, b.timer / 2600.0f);
      speed = 40;
      safeMs = 200;
      if (before / 170 != b.timer / 170) {
        tell(Event::Boom, 10 + dice.below(44), bossTop() + dice.below(20), 9 + dice.below(9));
        dropGem(10 + dice.below(44), bossTop(), true);
      }
      if (b.timer > 3000) {
        phase = Won;
        phaseMs = 0;
      }
      break;
    default: break;
  }
  b.jaws = toward(b.jaws, open, 6 * dt);
  b.rise = toward(b.rise, rise, speed * dt);

  // The ledges it reaches are crushed, and so is the player.
  const float top = bossTop();
  if (y > top + (b.jaws > 0.5f ? 8 : 0) && phase == Falling) {
    hurt();
    if (phase == Falling) {
      y = top;
      vy = -175;
      ammo = maxAmmo();
      grounded = false;
    }
  }
}

// ---- Levels and upgrades ----

void Game::makeOffers() {
  int count = 0;
  bool gunOffered = false;
  if (hearts <= 2 && maxHearts < MostHearts)
    offers[count++] = Perk::Heart;
  if (level == 0 && !loop) { // something new to shoot with right away
    offers[count++] = static_cast<Perk>(dice.below(GunPerks));
    gunOffered = true;
  }
  // One gun at most, until so much is owned that nothing else is left to offer.
  // The three guns not being carried always are, so this comes to an end.
  for (int tries = 0; count < 3; ++tries) {
    const int pick = dice.below(PerkCount);
    const Perk perk = static_cast<Perk>(pick);
    const int most = perk == Perk::Ammo ? 3 : perk == Perk::Drone ? 2 : perk == Perk::Heart ? 9 : 1;
    bool fits = pick < GunPerks ? (!gunOffered || tries > 200) && carrying != pick + 1 : owned[pick] < most;
    fits &= perk != Perk::Heart || maxHearts < MostHearts;
    for (int i = 0; i < count; ++i)
      fits &= offers[i] != perk;
    if (!fits)
      continue;
    gunOffered |= pick < GunPerks;
    offers[count++] = perk;
  }
  choice = 0;
}

void Game::take(Perk perk) {
  const int index = static_cast<int>(perk);
  if (index < GunPerks) {
    carrying = index + 1;
  } else {
    ++owned[index];
    if (perk == Perk::Heart && maxHearts < MostHearts) {
      ++maxHearts;
      hearts = hearts + 2 < maxHearts ? hearts + 2 : maxHearts;
    }
  }
  ammo = maxAmmo();
}

void Game::choose(const Input &in) {
  if (in.up)
    choice = (choice + 2) % 3;
  if (in.down)
    choice = (choice + 1) % 3;
  if (in.pressed && phaseMs > 450) { // not with the last shot of the level
    take(offers[choice]);
    startLevel(level + 1);
  }
}

void Game::startLevel(int which) {
  level = which;
  phase = Falling;
  phaseMs = levelMs = 0;
  levelCombo = levelKills = 0;
  memset(cells, 0, sizeof(cells));
  memset(foes, 0, sizeof(foes));
  memset(shots, 0, sizeof(shots));
  memset(gems, 0, sizeof(gems));
  memset(crumbling, 0, sizeof(crumbling));
  boss = {};
  nextRow = 0;
  lastRow = 190 + 6 * level;
  piece = nullptr;
  pieceRow = gapRows = 0;
  recent[0] = recent[1] = -1;
  x = 32;
  y = 0;
  vx = 0;
  vy = 60;
  camera = level == BossLevel ? -40 : -PlayerLine;
  deepest = paidDepth = 0;
  grounded = trigger = rising = false;
  airJump = true;
  combo = 0;
  ammo = maxAmmo();
  shield = has(Perk::Shield);
  safeMs = 900;
  freezeMs = fireWait = pressMs = coyoteMs = stallMs = 0;
  droneX = x - 11;
  droneY = -11;
  if (level == BossLevel) {
    boss.state = Boss::Enter;
    boss.rise = -30;
    boss.maxHp = boss.hp = 90 + 50 * loop;
  }
  extend();
}

void Game::start(uint32_t seed) {
  new (this) Game(); // in place, because a second one would crowd the board's stack
  dice = Random(seed);
  facing = 1;
  hearts = maxHearts = 4;
  startLevel(0);
}

void Game::goDeeper() {
  ++loop;
  level = -1; // the upgrade leads to the first level
  makeOffers();
  phase = Choosing;
  phaseMs = 0;
}

void Game::step(const Input &input, uint32_t ms) {
  Input in = input;
  while (ms > 0) {
    const uint32_t part = ms < 8 ? ms : 8;
    ms -= part;
    phaseMs += part;
    if (freezeMs > 0) {
      freezeMs -= part;
      if (in.pressed) // remember a press made during the freeze
        pressMs = 110, trigger = !grounded;
    } else {
      clockMs += part;
      switch (phase) {
        case Falling: play(in, part); break;
        case Choosing: choose(in); break;
        case Dying:
          vy = fminf(MaxFall, vy + Gravity * part * 0.001f);
          y += vy * part * 0.001f;
          if (phaseMs > 1700)
            phase = Over;
          break;
        default: break;
      }
    }
    in.pressed = in.up = in.down = false;
  }
}
}
