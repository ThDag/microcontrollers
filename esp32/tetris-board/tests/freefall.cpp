// A bot falls down the whole well. It tries a few moves in a copy of the game,
// picks the best one, and carries it out after a human reaction time.
#include "Freefall.h"
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <thread>
#include <vector>

using namespace Freefall;
static int rowOf(float y) { return static_cast<int>(floorf(y / Cell)); }
static int columnOf(float x) { return static_cast<int>(floorf((x - Left) / Cell)); }
static bool floorAt(const Game &g, int row, int column) {
  const Tile t = g.at(row, column);
  return solid(t) || thin(t);
}

struct Move { int8_t steer; bool fire; };

struct Bot {
  uint32_t reaction = 180; // from seeing to doing
  uint32_t every = 120;    // between changes of mind
  bool shoots = true;
  int slips = 0;           // percent of decisions that are simply wrong
  Random hand;
  uint32_t clock = 0, decided = 0;
  struct Decision { uint32_t at; Move move; };
  std::vector<Decision> pending; // seen and decided, but not yet done
  Move now = {0, false};
  bool holding = false;

  static Input input(Move move, bool &held) {
    Input in = {};
    in.steer = move.steer;
    in.fire = move.fire;
    in.pressed = move.fire && !held;
    held = move.fire;
    return in;
  }

  static float worth(const Game &g, const Game &was) {
    float value = 170 * g.hearts + (g.y - was.y) * 1.1f + 14 * (g.kills - was.kills) +
                  1.5f * (g.bank - was.bank) + 14.0f * g.ammo / g.maxAmmo() + (g.shield ? 100 : 0);
    if (g.phase == Game::Choosing || g.phase == Game::Won)
      return value + 200;
    if (g.phase != Game::Falling)
      return -1000;
    if (g.boss.state != Boss::Away) { // staying up matters, not falling
      const float gap = g.bossTop() - g.y;
      value += 4 * (was.boss.hp - g.boss.hp) - (g.y - was.y) * 1.1f - (gap < 40 ? (40 - gap) * 2 : 0);
    }
    if (g.grounded) { // how far it is to a way down
      const int under = rowOf(g.y + 1), here = columnOf(g.x);
      int best = 9;
      for (int way = -1; way <= 1; way += 2)
        for (int c = here, n = 0; c >= 0 && c < Columns; c += way, ++n) {
          if (solid(g.at(under - 1, c)))
            break;
          if (!floorAt(g, under, c)) {
            if (n < best)
              best = n;
            break;
          }
        }
      value -= best == 9 ? 25 : 6 * best;
    }
    return value;
  }

  Move plan(const Game &g) {
    // What was decided earlier happens before this can take effect.
    Game start = g;
    bool held = holding;
    Move move = now;
    for (uint32_t t = 0; t < reaction; t += 15) {
      for (const Decision &d : pending)
        if (d.at <= clock + t)
          move = d.move;
      start.step(input(move, held), 15);
    }
    static const Move moves[] = {{0, 0}, {-1, 0}, {1, 0}, {0, 1}, {-1, 1}, {1, 1}};
    float best = -1e9f;
    Move choice = moves[0];
    for (const Move &first : moves) {
      if (first.fire && !shoots)
        continue;
      Game early = start;
      bool heldEarly = held;
      for (int t = 0; t < 11; ++t)
        early.step(input(first, heldEarly), 16);
      for (const Move &second : moves) {
        if (second.fire && !shoots)
          continue;
        Game late = early;
        bool heldLate = heldEarly;
        for (int t = 0; t < 26 && late.phase == Game::Falling; ++t)
          late.step(input(second, heldLate), 16);
        const float value = worth(late, g) - (first.fire ? 0.5f : 0);
        if (value > best) {
          best = value;
          choice = first;
        }
      }
    }
    return choice;
  }

  Input play(const Game &g, uint32_t ms) {
    clock += ms;
    if (g.phase == Game::Choosing) {
      Input in = {};
      in.pressed = g.phaseMs > 700;
      now = {0, false};
      pending.clear();
      holding = true;
      return in;
    }
    while (!pending.empty() && pending[0].at <= clock) {
      now = pending[0].move;
      pending.erase(pending.begin());
    }
    if (clock - decided >= every && g.phase == Game::Falling) {
      decided = clock;
      const Move move = plan(g);
      const Move slip = {static_cast<int8_t>(hand.below(3) - 1), hand.below(2) && shoots};
      pending.push_back({clock + reaction, hand.below(100) < slips ? slip : move});
    }
    return input(now, holding);
  }
};

struct Report {
  int level = 0;
  bool won = false;
  int hurts = 0, kills = 0, combo = 0;
  float seconds = 0;
};

struct Fall { // where a run starts, and for how many levels it goes on
  int level, levels, perk;
};
constexpr Fall FromTheTop = {0, 99, -1};

static Report fall(uint32_t seed, Bot bot, Fall from) {
  std::unique_ptr<Game> game(new Game()); // threads have small stacks
  Game &g = *game;
  g.start(seed);
  if (from.perk >= 0)
    g.take(static_cast<Perk>(from.perk));
  if (from.level)
    g.startLevel(from.level);
  Report r;
  uint32_t seen = 0;
  // The board steps by whatever time a picture took.
  const uint32_t ms = seed % 2 ? 10 : 27;
  for (uint32_t t = 0; t < 1200000; t += ms) {
    g.step(bot.play(g, ms), ms);
    for (; seen < g.eventTotal; ++seen)
      r.hurts += g.events[seen % Game::EventCount].type == Event::Hurt;
    assert(g.x >= Left && g.x <= Right && g.hearts <= g.maxHearts && g.ammo >= 0);
    assert(!std::isnan(g.y) && !std::isnan(g.vx));
    if (g.phase == Game::Falling) // the dead drop out of the picture
      assert(g.y >= g.camera - 60 && g.y < g.camera + ViewHeight);
    r.seconds = t * 0.001f;
    if (g.phase == Game::Won || g.phase == Game::Over || g.level >= from.level + from.levels)
      break;
  }
  r.level = g.level;
  r.kills = g.kills;
  r.combo = g.bestCombo;
  r.won = g.phase == Game::Won;
  assert(r.won || g.phase == Game::Over || g.level >= from.level + from.levels);
  return r;
}

// Spreads the runs over the processor's cores.
static std::vector<Report> fallMany(int runs, const Bot &bot, Fall from = FromTheTop) {
  std::vector<Report> reports(runs);
  std::vector<std::thread> threads;
  const int cores = std::max(1u, std::thread::hardware_concurrency());
  for (int c = 0; c < cores; ++c)
    threads.emplace_back([&, c] {
      for (int i = c; i < runs; i += cores) {
        Bot player = bot;
        player.hand = Random(i + 1);
        reports[i] = fall(1000 + i * 77, player, from);
      }
    });
  for (auto &t : threads)
    t.join();
  return reports;
}

static int percentPast(const std::vector<Report> &reports, int level) {
  int count = 0;
  for (const Report &r : reports)
    count += r.level > level || r.won;
  return count * 100 / static_cast<int>(reports.size());
}

// ---- Pieces of the well ----

// Every piece lets a body two cells wide through, from wherever it enters, and
// never needs a jump. Bricks can be shot and crumbling ledges give way.
static void checkPieces() {
  for (int p = 0; p < pieceCount; ++p) {
    const char *rows = pieces[p].rows;
    const int height = strlen(rows) / Columns;
    assert(strlen(rows) % Columns == 0 && pieces[p].from < BossLevel);
    const auto mark = [&](int row, int column) {
      return column < 0 || column >= Columns ? '#' : row < 0 || row >= height ? '.' : rows[row * Columns + column];
    };
    for (int row = 0; row < height; ++row)
      for (int c = 0; c < Columns; ++c) {
        const char m = mark(row, c);
        assert(strchr(".#BG-~^F*wfs", m));
        if (m == 'w')
          assert(strchr("#BG-~", mark(row + 1, c)));
        if (m == '^')
          assert(mark(row + 1, c) == '#');
        if (m == 'F')
          assert(c == 0 || c == Columns - 1);
        if (m == 's')
          assert(mark(row, c < Columns / 2 ? c - 1 : c + 1) == '#');
      }
    const auto open = [&](int row, int c) {
      return c >= 0 && c + 1 < Columns && !strchr("#-^", mark(row, c)) && !strchr("#-^", mark(row, c + 1));
    };
    // Walking is over any floor, falling needs both cells below open. A step
    // up of one cell is a hop.
    bool reach[20][Columns] = {};
    assert(height < 19);
    for (int c = 0; c + 1 < Columns; ++c)
      reach[0][c] = open(0, c);
    for (int row = 0; row <= height; ++row) {
      for (int pass = 0; pass < Columns; ++pass)
        for (int c = 0; c + 1 < Columns; ++c)
          if (open(row, c) && ((c && reach[row][c - 1]) || (c + 2 < Columns && reach[row][c + 1])))
            reach[row][c] = true;
      bool any = false;
      for (int c = 0; c + 1 < Columns; ++c)
        if (reach[row][c] && open(row + 1, c))
          reach[row + 1][c] = any = true;
      if (row < height && !any)
        printf("Piece %d is shut at row %d\n", p, row);
      assert(row == height || any);
    }
  }
}

// ---- Rules ----

static const Input Rest = {};
static Input holding(float steer = 0) { return {steer, true, false, false, false}; }
static Input pressing(float steer = 0) { return {steer, true, true, false, false}; }

static void run(Game &g, uint32_t ms, Input in = Rest) {
  for (uint32_t t = 0; t < ms; t += 5) {
    g.step(in, 5);
    in.pressed = in.up = in.down = false;
  }
}

static bool happened(const Game &g, Event::Type type, uint32_t since) {
  for (uint32_t i = since; i < g.eventTotal; ++i)
    if (g.events[i % Game::EventCount].type == type)
      return true;
  return false;
}

// The first rows of every level are empty, which makes them a place to test.
static void clear(Game &g, int level = 0) {
  g.start(3);
  g.startLevel(level);
  g.safeMs = 0;
  for (Foe &foe : g.foes)
    foe.on = false;
}

static Foe &put(Game &g, Kind kind, float dx, float dy) {
  Foe &foe = g.foes[0];
  foe = {};
  foe.on = true;
  foe.kind = kind;
  foe.side = 1;
  foe.hp = breed(kind).hp;
  foe.x = g.x + dx;
  foe.y = g.y + dy;
  return foe;
}

static void checkRules() {
  static Game g;
  // Firing holds the fall back and uses up shots, and only a landing on
  // somebody or something gives them back.
  clear(g);
  run(g, 100);
  const float falling = g.vy;
  run(g, 300, pressing());
  assert(falling > 80 && g.vy < 40 && g.ammo < g.maxAmmo());
  const int left = g.ammo;
  run(g, 60);
  assert(g.ammo == left);
  put(g, Kind::Puff, 0, 16);
  g.foes[0].hp = 9;
  uint32_t mark = g.eventTotal;
  run(g, 250);
  assert(happened(g, Event::Stomp, mark) && !g.foes[0].on);
  assert(g.combo == 1 && g.ammo == g.maxAmmo() && g.hearts == 4 && g.vy < 0);

  // Shots kill from afar and count for the chain too.
  clear(g);
  put(g, Kind::Bat, 0, 40);
  run(g, 400, pressing());
  assert(!g.foes[0].on && g.combo == 1 && g.hearts == 4);

  // Shells shrug off bullets but not boots. Urchins are the other way round.
  clear(g);
  put(g, Kind::Shell, 0, 36);
  mark = g.eventTotal;
  const float shelf = g.foes[0].y; // there is no floor here to hold it up
  for (int i = 0; i < 200; ++i) {
    g.step(i ? i < 20 ? holding() : Rest : pressing(), 5);
    g.foes[0].y = shelf;
    if (i == 60)
      assert(g.foes[0].on && happened(g, Event::Ping, mark));
  }
  assert(!g.foes[0].on && g.hearts == 4);
  clear(g);
  put(g, Kind::Urchin, 0, 16);
  run(g, 350);
  assert(g.foes[0].on && g.hearts == 3 && g.safeMs > 0);
  clear(g);
  g.take(Perk::Iron);
  put(g, Kind::Urchin, 0, 16);
  run(g, 300);
  assert(!g.foes[0].on && g.hearts == 4);

  // Walking into somebody hurts once, then there is time to get away.
  clear(g);
  put(g, Kind::Bat, 0, -4);
  run(g, 200);
  assert(g.hearts == 3);
  put(g, Kind::Bat, 0, -4);
  run(g, 200);
  assert(g.hearts == 3);

  // The shield takes one hit in every level, the phoenix one death.
  clear(g);
  g.take(Perk::Shield);
  g.take(Perk::Phoenix);
  g.startLevel(1);
  assert(g.shield);
  g.safeMs = 0;
  put(g, Kind::Bat, 0, -4);
  run(g, 100);
  assert(!g.shield && g.hearts == 4);
  g.hearts = 1;
  g.safeMs = 0;
  put(g, Kind::Bat, 0, -4);
  run(g, 200);
  assert(g.hearts == 2 && g.phase == Game::Falling && !g.has(Perk::Phoenix));
  g.hearts = 1;
  g.safeMs = 0;
  put(g, Kind::Bat, 0, -4);
  run(g, 100);
  assert(g.phase == Game::Dying);
  run(g, 2500);
  assert(g.phase == Game::Over);

  // Landing ends a chain and pays for it. Then a tap hops and a hold leaps.
  clear(g);
  bool stood = false;
  for (int seed = 1; seed < 60 && !stood; ++seed) {
    g.start(seed);
    for (int i = 0; i < 900 && !g.grounded && g.phase == Game::Falling; ++i) {
      for (Foe &foe : g.foes)
        foe.on = false;
      g.safeMs = 100;
      g.combo = 6;
      g.bank = 0;
      g.step(Rest, 5);
    }
    stood = g.grounded && !g.combo;
  }
  assert(stood && g.bank == 9 && g.ammo == g.maxAmmo());
  float height[2];
  for (int hold = 0; hold < 2; ++hold) {
    const float ground = g.y;
    float top = g.y;
    run(g, 40, pressing());
    for (int i = 0; i < 200 && !g.grounded; ++i) {
      for (Foe &foe : g.foes)
        foe.on = false;
      g.step(hold ? holding() : Rest, 5);
      top = fminf(top, g.y);
    }
    assert(g.grounded && g.ammo == g.maxAmmo()); // holding on does not fire
    height[hold] = ground - top;
  }
  assert(height[0] > 4 && height[0] < 14 && height[1] > 19 && height[1] < 27);

  // Those who wait are found, bitten once, and left alone for a while.
  mark = g.eventTotal;
  const int hearts = g.hearts;
  int waited = 0;
  for (; waited < 12000 && g.hearts == hearts; waited += 5) {
    for (Foe &foe : g.foes)
      foe.on &= foe.kind == Kind::Ghost;
    g.step(Rest, 5);
  }
  assert(happened(g, Event::Roar, mark) && waited > 3000 && g.hearts == hearts - 1);
  for (const Foe &foe : g.foes)
    assert(!foe.on || foe.kind != Kind::Ghost);

  // Upgrades: always three different ones that still do something.
  for (int seed = 1; seed < 300; ++seed) {
    g.start(seed);
    for (int level = 0; level < BossLevel + 6; ++level) {
      g.hearts = 1 + seed % 4;
      g.goDeeper();
      int gunsOffered = 0;
      for (int i = 0; i < 3; ++i) {
        const int perk = static_cast<int>(g.offers[i]);
        assert(perk < PerkCount && g.offers[i] != g.offers[(i + 1) % 3]);
        gunsOffered += perk < GunPerks;
        assert(perk >= GunPerks || perk + 1 != g.gunIndex());
        assert(g.offers[i] != Perk::Heart || g.maxHearts < Game::MostHearts);
      }
      assert(gunsOffered <= 1 || level > 8); // later there may be nothing else left
      Input down = {};
      down.down = true;
      run(g, 500, down);
      const Perk wanted = g.offers[1];
      run(g, 10, pressing());
      assert(g.phase == Game::Falling && g.level == 0 && g.loop == level + 1 && g.has(wanted) == (static_cast<int>(wanted) >= GunPerks));
      assert(g.ammo == g.maxAmmo());
    }
  }

  // The boss only feels shots down its open throat.
  clear(g, BossLevel);
  assert(g.boss.state == Boss::Enter && g.boss.hp == g.boss.maxHp);
  g.boss.state = Boss::Warn;
  g.boss.timer = -5000;
  g.boss.rise = g.boss.jaws = 0;
  g.x = 32;
  run(g, 700, pressing());
  assert(g.boss.hp == g.boss.maxHp);
  g.boss.state = Boss::Spit;
  g.boss.timer = 0;
  g.boss.jaws = 1;
  g.ammo = 8;
  g.y = g.camera + 40;
  run(g, 700, pressing());
  assert(g.boss.hp < g.boss.maxHp);
}

int main() {
  checkPieces();
  checkRules();

  // Doing nothing gets nowhere.
  for (uint32_t seed = 1; seed < 40; ++seed) {
    static Game g;
    g.start(seed);
    for (uint32_t t = 0; t < 300000 && g.phase == Game::Falling; t += 10)
      g.step(Rest, 10);
    assert(g.phase == Game::Dying && g.level == 0);
  }

  Bot sharp;
  const auto best = fallMany(16, sharp);
  printf("Sharp bot: %d%% beat the boss\n", percentPast(best, BossLevel));
  assert(percentPast(best, BossLevel) >= 85);

  // Slower, less certain and often plain wrong, like somebody new to it.
  Bot clumsy;
  clumsy.reaction = 250;
  clumsy.every = 200;
  clumsy.slips = 20;
  const auto usual = fallMany(48, clumsy);
  float seconds = 0, kills = 0, hurts = 0;
  for (const Report &r : usual) {
    seconds += r.seconds;
    kills += r.kills;
    hurts += r.hurts;
  }
  printf("Clumsy bot: ");
  for (int level : {0, 2, 5, 8, BossLevel})
    printf("%d%% past level %d, ", percentPast(usual, level), level + 1);
  printf("%.0f s a run, a kill every %.1f s, a hit every %.0f s\n", seconds / usual.size(),
         seconds / kills, seconds / hurts);
  assert(percentPast(usual, 0) >= 90);
  assert(percentPast(usual, 2) >= 45);
  assert(percentPast(usual, BossLevel) <= 60);

  // Every gun gets through the hard part and past the boss.
  for (int gun = -1; gun < GunPerks; ++gun) {
    const int late = percentPast(fallMany(8, sharp, {9, 1, gun}), 9);
    const int boss = percentPast(fallMany(8, sharp, {BossLevel, 1, gun}), BossLevel);
    printf("Gun %d: %d%% through level 10, %d%% past the boss\n", gun + 1, late, boss);
    assert(late >= 60 && boss >= 60);
  }
  puts("Freefall is fair, and gets harder on the way down");
}
