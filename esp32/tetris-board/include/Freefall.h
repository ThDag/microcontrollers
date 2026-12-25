#pragma once

#include <stdint.h>
#include "Random.h"

// A fall down a well full of monsters, with guns in your boots. Firing brakes
// the fall, landing on a monster reloads, and kills chain until you touch the
// ground. Everything here is free of drawing and hardware so tests can play it.
//
// Distances are pixels, y grows downward, and times are milliseconds. The well
// is seven cells wide between two walls and is written row by row from seeded
// pieces while the player falls.
namespace Freefall {
constexpr int Cell = 8, Columns = 7, Left = 4, Right = Left + Columns * Cell;
constexpr int ViewHeight = 128;
constexpr int Areas = 4, LevelsPerArea = 3, BossLevel = Areas * LevelsPerArea;

enum class Tile : uint8_t {
  Empty, Rock, Brick, Ore, Ledge, Crumble, Spikes, JetLeft, JetRight
};
constexpr bool solid(Tile t) { return t == Tile::Rock || t == Tile::Brick || t == Tile::Ore; }
// Can be jumped through from below.
constexpr bool thin(Tile t) { return t == Tile::Ledge || t == Tile::Crumble; }
constexpr bool breakable(Tile t) { return t == Tile::Brick || t == Tile::Ore; }

// The well is put together from these. '#' rock, 'B' brick, 'G' ore, '-' ledge,
// '~' crumbling ledge, '^' spikes, 'F' flame jet, '*' gem, and places for
// a 'w'alker, a 'f'lyer or a 's'pitter.
struct Piece {
  uint8_t from; // first level it appears in
  const char *rows;
};
extern const Piece pieces[];
extern const int pieceCount;

struct Input {
  float steer;   // -1 left to 1 right
  bool fire;     // a boot button is held
  bool pressed;  // and went down just now
  bool up, down; // choosing an upgrade
};

enum class Kind : uint8_t { Grub, Bat, Urchin, Shell, Puff, Spitter, Wasp, Ghost, Count };
struct Breed {
  uint8_t halfWidth, halfHeight, hp, gems;
  uint8_t score;
  bool spiky;   // hurts to land on
  bool armored; // shots bounce off
};
const Breed &breed(Kind kind);

struct Foe {
  bool on;
  Kind kind;
  int8_t side;  // the way it faces
  uint8_t mode; // Bat: awake. Wasp: 0 hover, 1 aim, 2 dash, 3 rest.
  int16_t hp;
  uint16_t flash;
  int32_t timer;
  float x, y, vx, vy; // center
};

struct Shot {
  enum Type : uint8_t { Bullet, Helper, Rocket, Spark, Spit, Spine };
  bool on;
  Type type;
  uint8_t damage;
  int16_t life;
  float x, y, vx, vy;
  bool hostile() const { return type >= Spit; }
};

struct Gem {
  bool on, loose; // loose ones fall, the others hang in the air
  int16_t life;
  float x, y, vx, vy;
};

// Upgrades between levels. The first four replace the gun.
enum class Perk : uint8_t {
  Scatter, Laser, Rapid, Rocket,
  Heart, Ammo, Magnet, Shield, Bombs, Drone, Jump, Leech, Sparks, Iron, Phoenix, Count
};
constexpr int PerkCount = static_cast<int>(Perk::Count), GunPerks = 4;

struct Gun {
  uint8_t ammo, extra; // and how much more the ammo upgrade gives
  uint16_t delayMs;
  uint8_t kick;        // upward speed after a shot
  uint8_t damage, bite; // to monsters, and to the boss
};

// What just happened, for pictures and shaking. Newest at total - 1.
struct Event {
  enum Type : uint8_t {
    Fire, Beam, Impact, Ping, Kill, Stomp, Boom, Break, Land, Jump, Hurt, Blocked,
    Empty, GemTaken, Healed, ComboPaid, CoreHit, Revived, Died, Roar
  };
  Type type;
  int16_t x, y, value;
};

struct Boss {
  enum State : uint8_t { Away, Enter, Idle, Spit, Aim, Lunge, Sink, Warn, Spines, Dying };
  State state;
  uint8_t lanes; // one bit for each of the four columns spines come up
  int hp, maxHp;
  int32_t timer;
  float rise;    // how far it has come up from the bottom of the screen
  float jaws;    // 0 shut to 1 open
  uint16_t flash;
  int volley;
};

struct Game {
  enum Phase : uint8_t { Falling, Choosing, Dying, Won, Over };

  void start(uint32_t seed);
  void step(const Input &input, uint32_t ms);
  // After winning: the whole well again, harder, with everything you own.
  void goDeeper();

  // For tests and pictures: drop straight into a level.
  void startLevel(int which);
  void take(Perk perk);

  Tile at(int row, int column) const;
  int jet(int row) const; // 0 off, 1 about to light, 2 burning
  int area() const { return level < BossLevel ? level / LevelsPerArea : Areas; }
  const Gun &gun() const;
  int gunIndex() const { return carrying; }
  int maxAmmo() const;
  bool has(Perk p) const { return owned[static_cast<int>(p)] > 0; }
  float bossTop() const { return camera + ViewHeight - 24 - boss.rise; }
  float progress() const; // through the level, 0 to 1

  static constexpr int FoeCount = 22, ShotCount = 40, GemCount = 36, EventCount = 32;
  static constexpr int GemsPerHeart = 45, MostHearts = 7;

  Phase phase;
  uint32_t phaseMs, levelMs, clockMs;
  int level, loop;
  uint32_t score;
  int kills, bestCombo, levelCombo, levelKills;

  float x, y, vx, vy; // middle of the feet
  int facing;
  bool grounded;
  int hearts, maxHearts, ammo, combo, bank; // bank: gems toward the next heart
  bool shield;
  int32_t safeMs, freezeMs, fireWait;
  float droneX, droneY;

  float camera; // world height of the top of the screen
  Foe foes[FoeCount];
  Shot shots[ShotCount];
  Gem gems[GemCount];
  Boss boss;

  Perk offers[3];
  int choice;

  Event events[EventCount];
  uint32_t eventTotal;

private:
  static constexpr int RowsKept = 48;
  struct Crumbling { int row; int8_t column; int16_t ms; };

  void tell(Event::Type type, float ex, float ey, int value = 0);
  void set(int row, int column, Tile tile);
  void writeRow();
  void extend();
  Foe *spawn(Kind kind, float fx, float fy);
  void populate(char mark, int row, int column);
  void shoot(Shot::Type type, float sx, float sy, float svx, float svy, int life, int damage);
  void dropGem(float gx, float gy, bool loose);
  void addGems(int count);
  void play(const Input &in, uint32_t ms);
  void movePlayer(const Input &in, float dt, uint32_t ms);
  void jump(float speed);
  void fire();
  void beam(float bx, float by);
  void land();
  void hurt();
  void breakTile(int row, int column);
  void smash(int row, int column);
  void crumble(int row, int column);
  bool blocked(float px, float py) const;
  void stepFoes(float dt, uint32_t ms);
  void stepShots(float dt, uint32_t ms);
  void stepGems(float dt, uint32_t ms);
  void stepTiles(uint32_t ms);
  void stepBoss(float dt, uint32_t ms);
  void touchFoes(float feetBefore);
  void damage(Foe &foe, int amount);
  void kill(Foe &foe, bool stomped);
  void explode(float ex, float ey, float radius, int amount);
  void hitBoss(int amount);
  void makeOffers();
  void choose(const Input &in);

  Random dice;
  uint8_t cells[RowsKept][Columns];
  int nextRow, lastRow; // rows written, and the one the level ends at
  const Piece *piece;
  int pieceRow, gapRows, recent[2];
  bool mirrored;
  Crumbling crumbling[6];
  uint8_t owned[PerkCount];
  int carrying;
  int32_t pressMs, coyoteMs, stallMs;
  int leech;
  float deepest, paidDepth;
  bool trigger, rising, airJump;
};

extern const Gun guns[1 + GunPerks];
}
