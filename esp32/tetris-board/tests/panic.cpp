// A bot with human reaction times plays every micro-game at every speed.
#include "Panic.h"
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace Panic;
static const char *names[] = {"Catch", "Dodge", "Whack", "Find", "Copy", "Pump",
                              "Stop", "Shake", "Still", "Blow", "Flip", "Turn"};
constexpr uint32_t Tick = 10;

static Input rest() {
  Input in = {};
  in.facing = 1;
  return in;
}

struct Bot {
  uint32_t reaction;
  uint32_t nextPress;
  int lastSeen;
  uint32_t seenAt;
  float facing;

  void press(Input &in, int button, uint32_t now, uint32_t gap) {
    if (now < nextPress)
      return;
    in.pressed[button] = true;
    nextPress = now + gap;
  }

  Input play(const Round &r) {
    Input in = rest();
    const uint32_t now = r.age;
    if (now < reaction) { // still taking in the picture
      in.facing = facing = 1;
      return in;
    }
    float goTo = r.player;
    switch (r.kind) {
      case Kind::Catch:
        if (r.things[r.count].on)
          goTo = r.things[r.count].x;
        break;
      case Kind::Dodge: {
        float nearest = -100;
        for (const auto &rock : r.things) {
          if (rock.on && rock.y > nearest && rock.y < PlayerY + 9) {
            nearest = rock.y;
            if (fabsf(rock.x - r.player) < 13)
              goTo = rock.x > 32 ? rock.x - 15 : rock.x + 15;
          }
        }
        break;
      }
      case Kind::Whack:
        if (lastSeen != r.count) {
          lastSeen = r.count;
          seenAt = now;
        }
        if (now - seenAt >= reaction)
          press(in, r.target, now, 60);
        break;
      case Kind::Find:
        if (now > 3 * reaction) // looks over all four faces
          press(in, r.target, now, 100);
        break;
      case Kind::Copy:
        if (!r.showing() && r.progress() > Round::ShowPart + 0.06f)
          press(in, r.sequence[r.count], now, 230);
        break;
      case Kind::Pump:
        press(in, r.target * 2, now, 130);
        break;
      case Kind::Stop:
        if (now > 700 && fabsf(r.lift - r.target) < r.tolerance() * 0.6f)
          press(in, 3, now, 100);
        break;
      case Kind::Shake: in.jolt = 1.9f; break;
      case Kind::Blow: in.loud = true; break;
      case Kind::Flip: { // a wrist turns over in about a third of a second
        const float want = r.target < 0 ? -0.8f : 1;
        const float step = 5.5f * Tick / 1000;
        facing += fmaxf(-step, fminf(step, want - facing));
        in.facing = facing;
        break;
      }
      case Kind::Turn:
        in.spin = fmaxf(-130, fminf(130, (r.target - r.angle) * 5));
        break;
      default: break;
    }
    in.tilt = fmaxf(-1, fminf(1, (goTo - r.player) * 0.15f));
    return in;
  }
};

int main() {
  Random random(77);
  for (int k = 0; k < KindCount; ++k) {
    const Kind kind = static_cast<Kind>(k);
    for (int level = 0; level < 3; ++level) {
      int won = 0, idleWon = 0, mashed = 0;
      uint32_t shortest = 99999;
      constexpr int trials = 300;
      for (int i = 0; i < trials; ++i) {
        const float speed = level == 0 ? 1.075f : level == 1 ? 1.3f : 1.9f;
        Round r;
        r.start(kind, level, speed, random);
        if (r.limit < shortest)
          shortest = r.limit;
        Round idle = r, masher = r;
        Bot bot = {uint32_t(200 + random.below(100)), 0, -1, 0, 1};
        while (r.result == Round::Running)
          r.step(bot.play(r), Tick);
        won += r.result == Round::Won;
        while (idle.result == Round::Running)
          idle.step(rest(), Tick);
        idleWon += idle.result == Round::Won;
        while (masher.result == Round::Running) { // pounds on random buttons
          Input in = rest();
          in.jolt = 0.3f;
          if (masher.age % 80 == 0)
            in.pressed[random.below(4)] = true;
          masher.step(in, Tick);
        }
        mashed += masher.result == Round::Won;
      }
      printf("%-6s level %d: %4u ms, bot %3d%%, idle %3d%%, mashing %3d%%\n", names[k],
             level, shortest, won * 100 / trials, idleWon * 100 / trials,
             mashed * 100 / trials);
      assert(won >= trials * 95 / 100);
      if (kind != Kind::Still)
        assert(idleWon == 0);
      if (kind != Kind::Find && kind != Kind::Pump && kind != Kind::Stop)
        assert(mashed <= trials / 10);
    }
  }

  // A whole session: speeds up, then ends after four misses.
  Session s;
  s.start(5);
  assert(s.lives == 4 && s.phase == Session::Ready && s.speed() == 1);
  uint32_t kinds = 0;
  Kind last = Kind::Count;
  Bot bot = {};
  int seenLife = 0;
  while (s.score < 40) {
    if (s.phase == Session::Ready) {
      bot = Bot{220, 0, -1, 0, 1};
      if (s.phaseMs == 0) {
        assert(s.round.kind != last);
        last = s.round.kind;
        kinds |= maskOf(last);
        if (s.played == KindCount - 1)
          assert(kinds == AllKinds); // all of them before any repeat
      }
    }
    seenLife |= s.bonusLife;
    // Lose one on purpose, so there is room for the extra life.
    s.step(s.phase == Session::Playing && s.played ? bot.play(s.round) : rest(), Tick);
    assert(s.lives > 0);
  }
  assert(s.speed() > 1.7f && s.speed() <= 1.9f && s.round.level == 2 && seenLife);
  while (s.phase != Session::Over) {
    Input wrong = rest();
    wrong.jolt = 2; // ruins Still, wins nothing but Shake
    if (s.round.kind == Kind::Shake)
      wrong.jolt = 0;
    s.step(wrong, Tick);
  }
  assert(s.lives == 0);

  // Leaving out the microphone leaves out its game.
  for (uint32_t seed = 1; seed < 40; ++seed) {
    s.start(seed, AllKinds & ~maskOf(Kind::Blow));
    while (s.phase != Session::Over) {
      assert(s.round.kind != Kind::Blow);
      s.step(rest(), Tick);
    }
  }
  puts("Panic is winnable at every speed, and only by playing it");
}
