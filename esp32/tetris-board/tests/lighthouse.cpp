// A bot rows every night with human limits on turning and reacting, and the
// rules about looking, listening and time are checked one by one.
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
  bool careful; // looks around, rows quietly and saves the horn for the Eye
  Chart chart;
  uint32_t planAt;
  Vec target;
  Random hand;
  Input in;
  uint32_t thinkAt;

  Bot(bool care = true) : careful(care), planAt(0), target{0, 0}, hand(9), in(), thinkAt(0) {}

  Vec choose(const Game &g) {
    if (g.eye.state != Eye::None && g.eye.state != Eye::Gone) {
      // Circle at a distance, always moving.
      const Vec out = g.boat - g.eye.at;
      return g.eye.at + toward(bearing(out) + 0.5f) * 16;
    }
    const Vec dock = toward(bearing(g.boat)) * 7.6f; // the near side of the tower's rock
    if (g.aboard() == Seats || (g.aboard() && !g.waiting()))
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
    const Slam *slam = nullptr;
    for (const Slam &s : g.slams)
      if (s.time > 0 && s.time < Slam::Falls && distance(s.at, g.boat + g.velocity) < 4)
        slam = &s;
    int left = 0, right = 0;
    if (slam) { // back off if it lands ahead, or row out from under it
      bool back = dot(slam->at - g.boat, toward(g.heading)) > 0.5f;
      for (int i = 0; i < g.rockCount; ++i)
        back |= distance(g.boat + toward(g.heading) * 3.5f, g.rocks[i].at) < g.rocks[i].radius + 1.2f;
      left = right = back ? -1 : 1;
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
    // Past anything asleep: a few strokes, then glide until it settles.
    if (careful && !slam && g.stirring() > 0.45f)
      left = right = 0;
    in.held[0] = left > 0;
    in.held[1] = left < 0;
    in.held[2] = right > 0;
    in.held[3] = right < 0;

    // Where to look, relative to the bow.
    float aim = 0;
    const Lurker *worst = nullptr;
    for (int i = 0; i < g.plan.lurkers; ++i) {
      const Lurker &l = g.lurkers[i];
      const float d = distance(l.at, g.boat);
      // Only what a player could know: in view, or warned about.
      const bool seen = fabsf(wrap(bearing(l.at - g.boat) - g.viewAngle())) < 0.55f || &l == g.threat();
      if (l.state == Lurker::Stalking && seen && d < 20 && (!worst || d < distance(worst->at, g.boat)))
        worst = &l;
    }
    const bool fight = g.eye.state == Eye::Open || g.eye.state == Eye::Closed;
    if (g.eye.state == Eye::Open)
      aim = wrap(bearing(g.eye.at - g.boat) - g.heading);
    else if (worst)
      aim = wrap(bearing(worst->at - g.boat) - g.heading);
    else if (fight)
      aim = wrap(bearing(g.eye.at - g.boat) - g.heading);
    if (careful)
      in.turn = limit((aim - g.look) * 180 / Pi * 2.2f + hand.below(9) - 4, 85);
    if (careful && g.eye.ready())
      in.horn = true;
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
      for (int i = 0; i < MaxPlanks; ++i)
        assert(!g.plankThere[i] || chart.reaches(g.planks[i]));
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
  for (bool &b : g.plankThere)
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

static void looking() {
  Game g = quiet(1);
  g.rocks[g.rockCount++] = {{0, 40}, 2, 4, 0};
  assert(g.watching({0, 37}, 0.5f) && !g.watching({0, 46}, 0.5f)); // hidden behind
  assert(!g.watching({10, 34}, 0.5f) && !g.watching({0, 30 + StareRange + 1}, 0.5f));
  Input in = {};
  in.turn = 40;
  wait(g, 0.8f, in);
  assert(g.look > 1 && g.watching({10, 34}, 1) && !g.watching({0, 37}, 0.5f));
  wait(g, 2, in);
  assert(g.look == LookLimit && g.watching({3, 15}, 0.5f)); // almost straight back
  wait(g, 3);
  assert(g.look == LookLimit); // stays where it was turned to
  g.look = 0.15f;
  wait(g, 5);
  assert(g.look < 0.01f); // but settles on the bow

  // The tower's beam opens up the fog for a moment.
  g = quiet(3);
  g.flash = 0;
  assert(!g.watching({0, 54}, 0.5f));
  g.flash = 1;
  assert(g.watching({0, 54}, 0.5f));
}

static void rocksAndPlanks() {
  Game g = quiet(1); // a hard hit breaks a plank, a gentle one does not
  g.rocks[g.rockCount++] = {{0, 40}, 2, 4, 0};
  Input in = {};
  in.held[0] = in.held[2] = true;
  wait(g, 5, in);
  assert(g.hull == MaxHull - 1 && g.hits == 1 && distance(g.boat, {0, 40}) > 2.7f);
  g.velocity = {0, 0.9f};
  g.shield = 0;
  wait(g, 2);
  assert(g.hull == MaxHull - 1);

  g.plankThere[0] = g.plankThere[1] = true; // one mends it, the other stays for later
  g.planks[0] = g.planks[1] = g.boat;
  wait(g, 0.1f);
  assert(g.hull == MaxHull && g.hits == 1 && !g.plankThere[0] && g.plankThere[1]);
}

static void cold() {
  Game g = quiet(0);
  wait(g, 900);
  assert(g.phase == Game::Rowing && g.waiting() == 3); // the first night is patient

  g = quiet(1);
  g.hold = 1;
  g.souls[0].at = {0, 31};
  g.souls[1].at = {0, -40};
  wait(g, 3);
  assert(g.aboard() == 1 && g.taken == 0); // a last chance
  wait(g, 3);
  assert(g.taken == 1 && g.said == Say::Lost && g.souls[1].state == Soul::Waiting); // the farthest first
  g.boat = {0, 8};
  g.velocity = {0, 0};
  wait(g, 2);
  assert(g.saved == 1 && g.hold > 15); // hope for the other two
  g.boat = {0, 30};
  wait(g, 60);
  assert(g.phase == Game::Over && g.taken == 3 && !g.passed());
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
  Game g = stalk({0, 45}); // straight ahead, in plain view
  wait(g, 0.5f);
  assert(distance(g.lurkers[0].at, g.boat) >= 14.9f); // cannot come closer
  wait(g, 1.2f);
  assert(g.lurkers[0].state == Lurker::Fleeing && g.hits == 0);

  g = stalk({0, 45}); // watched, then let go too soon: it lunges
  g.look = 1.2f;
  wait(g, 1.2f);
  const float usual = 45 - g.lurkers[0].at.z;
  g = stalk({0, 45});
  wait(g, 0.6f);
  g.look = 1.2f;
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
  g.falseLights[0] = {{0, 40}, FalseLight::Luring, 0, 0, 0, false};
  wait(g, 0.1f);
  assert(g.falseLights[0].known > 10); // on the compass like anybody else
  g.look = 1;
  Input in = {};
  in.horn = true;
  g.step(in, Tick);
  assert(!g.falseLights[0].known); // until it does not answer
  g.look = 0;
  wait(g, 1.5f);
  assert(g.falseLights[0].state == FalseLight::Luring && g.falseLights[0].watched);
  wait(g, 1.2f);
  assert(g.falseLights[0].state == FalseLight::Exposed && g.hits == 0);

  g.falseLights[0] = {{0, 32}, FalseLight::Luring, 0, 0, 0, false};
  wait(g, 0.1f);
  assert(g.hits == 1 && g.jaws > 0);
}

static void sleepers() {
  auto beside = [](float z) {
    Game g = quiet(6);
    g.plan.sleepers = 1;
    g.sleepers[0] = Sleeper{{4, z}, 0, 0};
    g.hornWait = 0;
    return g;
  };
  Input row = {};
  row.held[0] = row.held[2] = true;
  Game g = beside(30);
  wait(g, 20); // stared at in silence, it sleeps
  assert(g.stirring() == 0 && g.hits == 0);

  g = beside(42); // rowing straight past wakes it
  wait(g, 8, row);
  assert(g.slams[0].time > 0 || g.hits);
  g = beside(42); // resting the oars whenever it stirs does not
  for (int i = 0; i < 30000 / int(Tick) && g.boat.z < 52; ++i) {
    g.step(g.stirring() > 0.45f ? Input() : row, Tick);
    assert(g.sleepers[0].rest <= 0 && !g.hits);
  }
  assert(g.boat.z >= 52);

  g = beside(40); // the horn, twice
  Input in = {};
  in.horn = true;
  g.step(in, Tick);
  assert(g.stirring() > 0.5f);
  g.sleepers[0].wake = 0.5f;
  g.hornWait = 0;
  g.step(in, Tick);
  g.step(Input(), Tick);
  assert(g.slams[0].time > 0);
  Game still = g;
  wait(still, 2.6f);
  assert(still.hull == MaxHull - 1);
  wait(g, 0.4f); // time to notice
  wait(g, 2.2f, row); // rowing clear from a standing start
  assert(g.hull == MaxHull);

  for (int brake = 0; brake < 2; ++brake) { // it reaches for where a moving boat will be
    g = beside(60);
    wait(g, 5, row);
    g.sleepers[0].at = g.boat + Vec{6, 6};
    g.sleepers[0].wake = 1.1f;
    g.step(row, Tick);
    assert(g.slams[0].time > 0 && g.slams[0].at.z > g.boat.z + 4);
    wait(g, 0.4f, row);
    Input back = {};
    back.held[1] = back.held[3] = true;
    wait(g, 2.4f, brake ? back : row);
    assert(g.hull == MaxHull - !brake);
  }
}

static void theEye() {
  Game g = quiet(LastNight);
  g.eye.at = {0, 46};
  g.eye.timer = 0;
  Input horn = {};
  horn.horn = true;
  g.step(Input(), Tick);
  assert(g.eye.state == Eye::Open);
  g.hornWait = 0;
  g.step(horn, Tick);
  assert(g.eye.wounds == 0); // not open wide yet
  wait(g, 1.7f);
  assert(g.eye.ready());
  g.step(horn, Tick);
  assert(g.eye.wounds == 0); // too soon after wasting the first
  Game missed = g;
  wait(g, 3);
  g.step(horn, Tick);
  assert(g.eye.wounds == 1 && g.eye.state == Eye::Hurt);
  wait(missed, 5.5f);
  assert(missed.eye.state != Eye::Open && missed.slams[0].time > 0);

  g = quiet(LastNight); // looking the other way does nothing
  g.eye.at = {0, 46};
  g.eye.timer = 0;
  g.look = 2;
  wait(g, 4);
  assert(g.eye.state == Eye::Open && g.eye.wide == 0);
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
static Tale playNight(int night, uint32_t seed, bool careful, bool row = true, float longest = 900) {
  Game g;
  g.start(night, seed);
  Bot bot(careful);
  while (g.phase != Game::Over && g.ageMs < longest * 1000)
    g.step(row ? bot.play(g) : Input(), Tick);
  assert(g.saved + g.taken + g.waiting() + g.aboard() <= g.plan.souls || night == Endless || night == LastNight);
  return {night == Endless ? g.phase != Game::Over : g.phase == Game::Over && g.passed(), g.saved, g.hits,
          g.ageMs * 0.001f};
}

int main() {
  openWater();
  rowing();
  looking();
  rocksAndPlanks();
  cold();
  rescue();
  lurkers();
  falseLights();
  sleepers();
  theEye();
  waves();

  int carelessWins = 0;
  for (int night = 0; night < StoryNights; ++night) {
    const Tale t = playNight(night, 1, true), rash = playNight(night, 1, false),
               idle = playNight(night, 1, true, false, 400);
    printf("Night %d %-10s bot %s, %d/%d home, %d hits, %3.0f s. Only looking ahead: %s, %d home, %d hits\n",
           night + 1, plans[night].name, t.passed ? "passed" : "FAILED", t.saved, plans[night].souls, t.hits,
           t.seconds, rash.passed ? "passed" : "failed", rash.saved, rash.hits);
    assert(!idle.passed && idle.saved == 0);
    carelessWins += rash.passed;
    assert(t.passed && t.seconds > 40 && t.seconds < 420);
  }
  assert(carelessWins <= 2); // once there are creatures, looking around is the game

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
