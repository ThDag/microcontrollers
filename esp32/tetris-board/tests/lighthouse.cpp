// A bot rows every night with human limits on turning and reacting, and the
// rules about light are checked one by one.
#include "Lighthouse.h"
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Lighthouse;
constexpr uint32_t Tick = 16;

static float limit(float v, float most) { return fmaxf(-most, fminf(most, v)); }

// Finds a way through the rocks on a 2 m grid.
struct Chart {
  static constexpr int Size = 72;
  static constexpr float Cell = 2;
  float cost[Size][Size];
  bool blocked[Size][Size];

  static Vec at(int x, int y) { return {(x - Size / 2 + 0.5f) * Cell, (y - Size / 2 + 0.5f) * Cell}; }
  static int cell(float v) { return int(floorf(v / Cell)) + Size / 2; }
  static bool valid(int x, int y) { return x >= 0 && y >= 0 && x < Size && y < Size; }

  void stamp(Vec middle, float radius, bool value) {
    for (int y = cell(middle.z - radius); y <= cell(middle.z + radius); ++y)
      for (int x = cell(middle.x - radius); x <= cell(middle.x + radius); ++x)
        if (valid(x, y) && distance(at(x, y), middle) < radius)
          blocked[y][x] = value;
  }

  void plot(const Game &g, Vec target, float room, bool creatures) {
    for (int y = 0; y < Size; ++y)
      for (int x = 0; x < Size; ++x) {
        blocked[y][x] = length(at(x, y)) > SeaRadius;
        cost[y][x] = 1e9f;
      }
    stamp({0, 0}, 6.2f, true);
    for (int i = 0; i < g.rockCount; ++i)
      stamp(g.rocks[i].at, g.rocks[i].radius + room, true);
    if (creatures) {
      for (const FalseLight &f : g.falseLights)
        if (f.state == FalseLight::Luring)
          stamp(f.at, 6, true);
      for (int i = 0; i < g.plan.sleepers; ++i)
        stamp(g.sleepers[i].at, 3.4f, true);
      if (g.eye.state != Eye::None && g.eye.state != Eye::Gone)
        stamp(g.eye.at, 11, true);
    }
    stamp(target, 3, false);
    std::vector<int> open;
    const int tx = cell(target.x), ty = cell(target.z);
    if (!valid(tx, ty))
      return;
    cost[ty][tx] = 0;
    open.push_back(ty * Size + tx);
    for (size_t i = 0; i < open.size(); ++i) { // relaxes until nothing improves
      const int x = open[i] % Size, y = open[i] / Size;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
          const int nx = x + dx, ny = y + dy;
          if (!valid(nx, ny) || blocked[ny][nx])
            continue;
          const float next = cost[y][x] + (dx && dy ? 1.414f : 1);
          if (next < cost[ny][nx] - 0.001f) {
            cost[ny][nx] = next;
            open.push_back(ny * Size + nx);
          }
        }
    }
  }
  bool reaches(Vec from) const {
    const int x = cell(from.x), y = cell(from.z);
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx)
        if (valid(x + dx, y + dy) && cost[y + dy][x + dx] < 1e8f)
          return true;
    return false;
  }
  // Follows the chart downhill for a few meters.
  Vec ahead(Vec from, int steps) const {
    int x = cell(from.x), y = cell(from.z);
    for (int i = 0; i < steps; ++i) {
      int bx = x, by = y;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
          if (valid(x + dx, y + dy) && cost[y + dy][x + dx] < (valid(by, bx) ? cost[by][bx] : 2e9f))
            bx = x + dx, by = y + dy;
      x = bx;
      y = by;
    }
    return at(x, y);
  }
};

struct Bot {
  bool useLamp;
  Chart chart;
  uint32_t planAt;
  Vec target;
  Random hand;
  Input in;
  uint32_t thinkAt;

  Bot(bool lamp = true) : useLamp(lamp), planAt(0), target{0, 0}, hand(9), in(), thinkAt(0) {}

  Vec choose(const Game &g) {
    const float home = length(g.boat);
    const bool needOil = g.towerLit() && g.oil < home / 1.6f + 16;
    if (g.eye.state != Eye::None && g.eye.state != Eye::Gone) {
      if (g.oil < 45) {
        float best = 1e9f;
        Vec at = g.boat;
        for (int i = 0; i < MaxBarrels; ++i)
          if (g.barrelThere[i] && distance(g.barrels[i], g.boat) < best)
            best = distance(g.barrels[i], g.boat), at = g.barrels[i];
        if (best < 1e8f)
          return at;
      }
      // Circle at a distance, always moving.
      const Vec out = g.boat - g.eye.at;
      return g.eye.at + toward(bearing(out) + 0.5f) * 16;
    }
    const Vec dock = toward(bearing(g.boat)) * 7.6f; // the near side of the tower's rock
    if (g.aboard() == Seats || needOil || (g.aboard() && !g.waiting()))
      return dock;
    float best = 1e9f;
    Vec at = dock;
    for (const Soul &s : g.souls)
      if (s.state == Soul::Waiting && distance(s.at, g.boat) < best)
        best = distance(s.at, g.boat), at = s.at;
    return at;
  }

  void think(const Game &g) {
    if (g.ageMs >= planAt || planAt == 0) {
      planAt = g.ageMs + 400;
      target = choose(g);
      chart.plot(g, target, 1.9f, true);
      if (!chart.reaches(g.boat)) // squeeze past if there is no roomy way
        chart.plot(g, target, 1.2f, false);
    }
    in = Input{};
    const float far = distance(target, g.boat), speed = length(g.velocity);
    Vec go = far < 5 ? target : chart.ahead(g.boat, 4);
    float want = bearing(go - g.boat);
    bool pushOn = true;
    if (g.wave.on && g.wave.ahead > -4 && g.wave.ahead < 34 && length(g.boat) > DockRange) {
      const float bow = wrap(g.wave.from - g.heading);
      want = fabsf(bow) < Pi / 2 ? g.wave.from : g.wave.from + Pi;
      pushOn = false;
    }
    const float off = wrap(want - g.heading);
    const float stopAt = length(target) < 8 ? 0.8f : 3.0f; // the dock, or a person
    bool slam = false;
    for (const Slam &s : g.slams)
      slam |= s.time > 0 && distance(s.at, g.boat) < 4;
    int left = 0, right = 0;
    if (slam) { // straight out of the way, whichever way is clear
      bool rock = false;
      for (int i = 0; i < g.rockCount; ++i)
        rock |= distance(g.boat + toward(g.heading) * 3.5f, g.rocks[i].at) < g.rocks[i].radius + 1.2f;
      left = right = rock ? -1 : 1;
    } else if (g.eye.state == Eye::Open) {
      const float side = wrap(bearing(g.eye.at - g.boat) - g.heading);
      if (fabsf(side) > 1.1f)
        left = side > 0 ? 1 : -1, right = -left;
    } else if (far < stopAt + 1.5f && g.eye.state != Eye::Closed && g.eye.state != Eye::Open) {
      if (speed > 1.2f && dot(g.velocity, toward(g.heading)) > 0)
        left = right = -1;
      else if (far > stopAt)
        left = off > -0.4f, right = off < 0.4f;
    } else if (fabsf(off) > 0.9f) {
      left = off > 0 ? 1 : -1;
      right = -left;
    } else {
      left = pushOn || off > 0.1f ? off > -0.22f : 0;
      right = pushOn || off < -0.1f ? off < 0.22f : 0;
    }
    in.held[0] = left > 0;
    in.held[1] = left < 0;
    in.held[2] = right > 0;
    in.held[3] = right < 0;

    // Where to point the lamp, relative to the bow.
    float aim = limit(wrap(bearing(go - g.boat) - g.heading), 1);
    const Lurker *worst = nullptr;
    for (int i = 0; i < g.plan.lurkers; ++i) {
      const Lurker &l = g.lurkers[i];
      const float d = distance(l.at, g.boat);
      // Only what a player could know: in view, or warned about.
      const bool seen = fabsf(wrap(bearing(l.at - g.boat) - g.viewAngle())) < 0.55f || &l == g.threat();
      if (l.state == Lurker::Stalking && seen && d < 20 && (!worst || d < distance(worst->at, g.boat)))
        worst = &l;
    }
    if (g.eye.state == Eye::Open)
      aim = wrap(bearing(g.eye.at - g.boat) - g.heading);
    else if (worst)
      aim = wrap(bearing(worst->at - g.boat) - g.heading);
    else if (g.eye.state == Eye::Closed)
      aim = wrap(bearing(g.eye.at - g.boat) - g.heading) > 0 ? -0.9f : 0.9f;
    else if (g.plan.sleepers) {
      float best = 1e9f;
      for (float a = -1.3f; a <= 1.3f; a += 0.1f) {
        bool wakes = false;
        for (int i = 0; i < g.plan.sleepers; ++i) {
          const Vec to = g.sleepers[i].at - g.boat;
          wakes |= length(to) < g.sight() + 3 &&
                   fabsf(wrap(bearing(to) - g.heading - a)) < BeamHalfWidth + 0.12f + 0.6f / length(to);
        }
        const float score = fabsf(a - aim) + (wakes ? 100 : 0);
        if (score < best)
          best = score, in.turn = a;
      }
      aim = in.turn;
    }
    if (useLamp)
      in.turn = limit((aim - g.beam) * 180 / Pi * 2.2f + hand.below(9) - 4, 85);
    else
      in.turn = 0;
    // Both ways are out of reach: swing the boat round to face it.
    if (useLamp && fabsf(aim) > BeamLimit && (worst || g.eye.state == Eye::Open) && !slam) {
      in.held[0] = in.held[3] = aim > 0;
      in.held[1] = in.held[2] = aim < 0;
    }
    if (g.plan.fog && g.hornWait <= 0 && !worst)
      in.horn = true;
  }

  Input play(const Game &g) {
    if (g.ageMs >= thinkAt) { // ten decisions a second
      thinkAt = g.ageMs + 100;
      think(g);
    }
    return in;
  }
};

#ifndef LIGHTHOUSE_BOT_ONLY
static void openWater() { // everybody can be reached on every sea
  Chart chart;
  int nights = 0;
  for (int night = 0; night <= Endless; ++night)
    for (uint32_t seed = 1; seed < (night == Endless ? 150u : 2u); ++seed) {
      Game g;
      g.start(night, seed);
      ++nights;
      assert(g.rockCount > 8);
      for (int i = 0; i < g.rockCount; ++i)
        assert(distance(g.rocks[i].at, g.boat) > g.rocks[i].radius + 3);
      chart.plot(g, night == LastNight ? g.boat : Vec{0, 7.5f}, 1.3f, false);
      assert(chart.reaches(g.boat));
      for (const Soul &s : g.souls)
        assert(s.state != Soul::Waiting || (chart.reaches(s.at) && length(s.at) < SeaRadius));
      for (int i = 0; i < MaxBarrels; ++i)
        assert(!g.barrelThere[i] || chart.reaches(g.barrels[i]));
    }
  printf("Charted %d seas with a way to everyone\n", nights);
}

static Game quiet(int night) { // a night with nothing in it but what a test adds
  Game g;
  g.start(night, 1);
  g.rockCount = 0;
  g.plan.lurkers = g.plan.falseLights = g.plan.sleepers = 0;
  for (Soul &s : g.souls)
    s.at = {0, -200};
  for (bool &b : g.barrelThere)
    b = false;
  g.boat = {0, 30};
  g.heading = 0;
  g.velocity = {0, 0};
  return g;
}
static void wait(Game &g, float seconds, Input in = Input()) {
  for (float t = 0; t < seconds; t += Tick * 0.001f)
    g.step(in, Tick);
}

static void rowing() {
  Game g = quiet(0);
  Input in = {};
  in.held[0] = in.held[2] = true;
  wait(g, 5, in);
  const float steady = length(g.velocity);
  assert(steady > 2 && steady < 3.6f && fabsf(g.boat.x) < 0.2f && g.boat.z > 36);
  in = Input{};
  wait(g, 6, in);
  assert(length(g.velocity) < 0.3f); // glides to a stop

  in.held[0] = true; // the left oar turns the boat right
  wait(g, 2, in);
  assert(g.heading > 0.5f && g.heading < 1.8f);
  const float turned = g.heading;
  in.held[1] = true; // both ways at once does nothing
  wait(g, 3, in);
  const float after = g.heading;
  wait(g, 1, in);
  assert(fabsf(g.heading - after) < 0.02f && turned < 2);

  // Tapping in time goes faster than holding.
  g = quiet(0);
  for (int i = 0; i < 5000 / int(Tick); ++i) {
    Input tap = {};
    for (int side = 0; side < 2; ++side) {
      const Oar &oar = g.oars[side];
      const bool now = oar.phase == 0 || (oar.phase > 0.75f && !oar.queued);
      tap.pressed[side * 2] = tap.held[side * 2] = now;
    }
    g.step(tap, Tick);
  }
  assert(length(g.velocity) > steady * 1.2f);

  // The sea has an edge, and it pushes back.
  g = quiet(0);
  g.boat = {0, SeaRadius - 2};
  in = Input{};
  in.held[0] = in.held[2] = true;
  wait(g, 40, in);
  assert(length(g.boat) < SeaRadius + 12);
}

static void rocksAndLamp() {
  Game g = quiet(1);
  g.rocks[g.rockCount++] = {{0, 40}, 2, 4, 0};
  assert(g.beamOn({0, 37}, 0.5f) && !g.beamOn({0, 46}, 0.5f)); // hidden behind
  assert(!g.beamOn({10, 34}, 0.5f) && !g.beamOn({0, 30 + g.sight() + 1}, 0.5f));
  Input in = {};
  in.turn = 40;
  wait(g, 0.8f, in);
  assert(g.beam > 1 && g.beamOn({10, 34}, 1) && !g.beamOn({0, 37}, 0.5f));
  wait(g, 2, in);
  assert(g.beam == BeamLimit);

  g.beam = 0; // a hard hit breaks a plank, a gentle one does not
  in = Input{};
  in.held[0] = in.held[2] = true;
  wait(g, 5, in);
  assert(g.hull == MaxHull - 1 && g.hits == 1 && distance(g.boat, {0, 40}) > 2.7f);
  g.velocity = {0, 0.9f};
  g.shield = 0;
  wait(g, 2);
  assert(g.hull == MaxHull - 1);

  // Oil runs out, a barrel helps, and the tower fills it up.
  g.oil = 1;
  wait(g, 2);
  assert(g.oil == 0 && g.sight() < 5);
  g.barrelThere[0] = true;
  g.barrels[0] = g.boat;
  wait(g, 0.1f);
  assert(g.oil > g.plan.oil * 0.35f && !g.barrelThere[0]);
  g.boat = {0, 8};
  g.velocity = {0, 0};
  wait(g, 3);
  assert(g.oil > g.plan.oil - 1);
}

static void rescue() {
  Game g = quiet(1); // four people, three seats
  wait(g, 0.6f);
  g.souls[0].at = {0, 50};
  Input in = {};
  in.horn = true;
  g.step(in, Tick);
  assert(g.horn > 0 && !g.souls[0].answering);
  wait(g, 0.7f);
  assert(!g.souls[0].answering); // the sound is still on its way
  wait(g, 0.5f);
  assert(g.souls[0].answering > 0 && g.souls[0].known > 20);
  for (int i = 0; i < 4; ++i)
    g.souls[i].at = {i - 1.5f, 32};
  wait(g, 1);
  assert(g.aboard() == Seats && g.waiting() == 1);
  wait(g, 0.1f);
  assert(g.said == Say::BoatFull);
  g.boat = {0, 8};
  g.velocity = {0, 0};
  wait(g, 3);
  assert(g.saved == 3 && g.aboard() == 0 && g.passed() && g.phase == Game::Rowing);
  assert(g.stars() == 1 && g.savedMask() == 7);
  wait(g, 5); // staying at the dock ends the night early
  assert(g.phase == Game::Dawn);
  wait(g, 5);
  assert(g.phase == Game::Over);
}

static void lurkers() {
  auto stalk = [](Vec at) {
    Game g = quiet(2);
    g.plan.lurkers = 1;
    g.lurkers[0].state = Lurker::Stalking;
    g.lurkers[0].at = at;
    return g;
  };
  Game g = stalk({0, 45}); // straight ahead, in the light
  wait(g, 0.5f);
  assert(distance(g.lurkers[0].at, g.boat) >= 15); // cannot come closer
  wait(g, 0.7f);
  assert(g.lurkers[0].state == Lurker::Fleeing && g.hits == 0);

  g = stalk({0, 45}); // lit, then let go too soon: it lunges
  g.beam = 1.2f;
  wait(g, 1.2f);
  const float usual = 45 - g.lurkers[0].at.z;
  g = stalk({0, 45});
  wait(g, 0.4f);
  g.beam = 1.2f;
  const float from = g.lurkers[0].at.z;
  wait(g, 1.2f);
  assert(from - g.lurkers[0].at.z > usual * 1.4f);

  g = stalk({0, 15}); // from behind
  assert(!g.threat());
  g.souls[0].state = Soul::Aboard;
  assert(g.threat()); // a passenger notices sooner
  wait(g, 12);
  assert(g.taken == 1 && g.hull == MaxHull); // and pays for it
  g.souls[1].state = Soul::Nobody;

  g = stalk({0, 15});
  wait(g, 12);
  assert(g.hull == MaxHull - 1);
}

static void falseLights() {
  Game g = quiet(4);
  wait(g, 0.6f);
  g.plan.falseLights = 1;
  g.falseLights[0] = {{0, 40}, FalseLight::Luring, 0, 0, false};
  Input in = {};
  in.horn = true; // it stays silent, and so stays off the compass
  g.step(in, Tick);
  wait(g, 1.5f);
  assert(g.falseLights[0].state == FalseLight::Luring && g.falseLights[0].lit);
  wait(g, 1.2f);
  assert(g.falseLights[0].state == FalseLight::Exposed && g.hits == 0);

  g.falseLights[0] = {{0, 32}, FalseLight::Luring, 0, 0, false};
  wait(g, 0.1f);
  assert(g.hits == 1 && g.jaws > 0);
}

static void sleepers() {
  Game g = quiet(6);
  g.plan.sleepers = 1;
  g.sleepers[0] = Sleeper{{0, 40}, 0, 0, false};
  g.beam = 1;
  wait(g, 20); // left in the dark, it sleeps
  assert(g.sleepers[0].wake == 0 && g.hits == 0);
  g.beam = 0;
  wait(g, 1.7f);
  assert(g.slams[0].time > 0);
  Game still = g;
  wait(still, 2.6f);
  assert(still.hull == MaxHull - 1);
  wait(g, 0.4f); // time to notice
  Input in = {};
  in.held[0] = in.held[2] = true;
  wait(g, 2.2f, in); // rowing clear from a standing start
  assert(g.hull == MaxHull);
}

static void waves() {
  for (int side = 0; side < 2; ++side) {
    Game g = quiet(5);
    g.wave.on = true;
    g.wave.ahead = 20;
    g.wave.from = side ? Pi / 2 : 0;
    wait(g, 4);
    assert(g.hull == MaxHull - side && g.wave.struck == (side == 1));
  }
}

struct Tale { bool passed; int saved, hits; float seconds; };
static Tale playNight(int night, uint32_t seed, bool lamp, bool row = true, float longest = 900) {
  Game g;
  g.start(night, seed);
  Bot bot(lamp);
  while (g.phase != Game::Over && g.ageMs < longest * 1000)
    g.step(row ? bot.play(g) : Input(), Tick);
  assert(g.saved + g.taken + g.waiting() + g.aboard() <= g.plan.souls || night == Endless || night == LastNight);
  return {night == Endless ? g.phase != Game::Over : g.phase == Game::Over && g.passed(), g.saved, g.hits,
          g.ageMs * 0.001f};
}

int main() {
  openWater();
  rowing();
  rocksAndLamp();
  rescue();
  lurkers();
  falseLights();
  sleepers();
  waves();

  int darkWins = 0;
  for (int night = 0; night < StoryNights; ++night) {
    const Tale t = playNight(night, 1, true), dark = playNight(night, 1, false),
               idle = playNight(night, 1, true, false, 400);
    printf("Night %d %-10s bot %s, %d/%d home, %d hits, %3.0f s. Lamp fixed ahead: %s, %d home, %d hits\n",
           night + 1, plans[night].name, t.passed ? "passed" : "FAILED", t.saved, plans[night].souls, t.hits,
           t.seconds, dark.passed ? "passed" : "failed", dark.saved, dark.hits);
    assert(!idle.passed && idle.saved == 0);
    darkWins += dark.passed;
    assert(t.passed && t.seconds > 40 && t.seconds < 420);
  }
  assert(darkWins <= 2); // once there are creatures, the lamp has to be aimed

  int total = 0, least = 99, most = 0;
  constexpr int Runs = 12;
  for (int seed = 1; seed <= Runs; ++seed) {
    const Tale t = playNight(Endless, seed * 977, true, true, 3000);
    assert(!t.passed); // it always ends
    total += t.saved;
    least = t.saved < least ? t.saved : least;
    most = t.saved > most ? t.saved : most;
  }
  printf("Long night: %d to %d home, %.1f on average\n", least, most, float(total) / Runs);
  assert(least >= 3 && total / Runs >= 8);
  puts("Lighthouse can be won, but not by idling");
}
#endif
