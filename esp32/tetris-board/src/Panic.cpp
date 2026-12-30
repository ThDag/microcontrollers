#include "Panic.h"
#include <math.h>

namespace Panic {
namespace {
float clamp(float v, float low, float high) { return fminf(high, fmaxf(low, v)); }

// Time allowed at normal speed, and the least that hands can manage.
struct Limit { uint16_t base, least; };
constexpr Limit limits[KindCount] = {
    {3600, 2100}, // Catch
    {4200, 2900}, // Dodge
    {4000, 2300}, // Whack
    {3200, 1700}, // Find
    {5400, 3700}, // Copy
    {4200, 2500}, // Pump
    {4600, 3000}, // Stop
    {4200, 2700}, // Shake
    {3800, 2800}, // Still
    {4200, 2700}, // Blow
    {4600, 3000}, // Flip
    {5000, 3100}, // Turn
};
constexpr float CandleSeconds = 0.13f;
}

void Round::start(Kind which, int difficulty, float speed, Random &random) {
  *this = {};
  dice = Random(1 + random.below(1 << 27));
  kind = which;
  level = difficulty;
  const Limit &l = limits[static_cast<int>(kind)];
  limit = fmaxf(l.least, l.base / speed);
  player = 32;
  decoy = -1;
  target = -1;

  switch (kind) {
    case Kind::Catch:
      goal = level == 2 ? 2 : 1;
      for (int i = 0; i < goal; ++i) // never straight above the basket
        startX[i] = (dice.below(2) ^ i) ? 48 + dice.below(8) : 8 + dice.below(8);
      break;
    case Kind::Dodge:
      goal = 3 + level;
      break;
    case Kind::Whack:
      goal = 3 + level;
      pickCorner();
      break;
    case Kind::Find:
      target = dice.below(4);
      break;
    case Kind::Copy:
      goal = 2 + level;
      for (int i = 0; i < goal; ++i)
        sequence[i] = dice.below(4);
      break;
    case Kind::Pump:
      goal = 7 + 2 * level;
      target = dice.below(2);
      break;
    case Kind::Stop:
      target = ShaftTop + 14 + dice.below(56);
      lift = ShaftBottom;
      break;
    case Kind::Blow:
      goal = 3 + level;
      break;
    case Kind::Flip:
      goal = level ? 2 : 1;
      if (level)
        limit += 1300;
      break;
    case Kind::Turn:
      target = (dice.below(2) ? 1 : -1) * (40 + dice.below(36));
      break;
    default:
      break;
  }
}

void Round::hit() {
  ++count;
  lastHit = age;
  if (count == goal)
    finish(Won);
}

void Round::pickCorner() {
  target = target < 0 ? dice.below(4) : (target + 1 + dice.below(3)) % 4;
  if (level == 2)
    decoy = (target + 1 + dice.below(3)) % 4;
}

int Round::litCorner() const {
  if (kind != Kind::Copy || !showing())
    return -1;
  const float at = progress() / ShowPart * goal;
  const int index = int(at);
  return at - index < 0.7f ? sequence[index] : -1; // gaps separate repeats
}

float Round::tolerance() const {
  return kind == Kind::Stop ? 9 - 1.5f * level : 14 - 2 * level;
}

void Round::stepCatch() {
  const float fall = goal == 1 ? 0.85f : 0.5f;
  for (int i = 0; i < goal; ++i) {
    Thing &egg = things[i];
    const float t = (progress() - i * 0.42f) / fall;
    if (t < 0 || i < count)
      continue;
    egg.on = true;
    egg.x = startX[i] + (level ? 7 * sinf(t * 9) : 0);
    egg.y = PlayerY * t * (0.5f + 0.5f * t); // speeds up on the way down
    if (t >= 1) {
      egg.on = false;
      if (fabsf(egg.x - player) > 10)
        return finish(Lost);
      hit();
    }
  }
}

void Round::stepDodge() {
  constexpr float fall = 0.36f;
  for (int i = 0; i < goal; ++i) {
    Thing &rock = things[i];
    const float t = (progress() - 0.04f - i * 0.58f / (goal - 1)) / fall;
    if (t < 0 || t > 1) {
      rock.on = false;
      continue;
    }
    if (!rock.on) { // aims at the runner, so standing still never works
      rock.on = true;
      startX[i] = clamp(player + dice.below(9) - 4, 6, 57);
    }
    rock.x = startX[i];
    rock.y = -8 + 122 * t;
    if (fabsf(rock.y - PlayerY) < 9 && fabsf(rock.x - player) < 9)
      finish(Lost);
  }
}

void Round::step(const Input &in, uint32_t ms) {
  if (result != Running)
    return;
  age += ms;
  const float dt = ms * 0.001f;
  int button = -1;
  for (int i = 0; i < 4; ++i) {
    if (in.pressed[i])
      button = i;
  }
  player = clamp(player + in.tilt * 125 * dt, 7, 56);

  switch (kind) {
    case Kind::Catch:
      stepCatch();
      break;
    case Kind::Dodge:
      stepDodge();
      break;
    case Kind::Whack:
      if (button >= 0) {
        if (button != target)
          return finish(Lost);
        hit();
        pickCorner();
      }
      break;
    case Kind::Find:
      if (button >= 0)
        finish(button == target ? Won : Lost);
      break;
    case Kind::Copy:
      if (button >= 0 && !showing()) {
        if (button != sequence[count])
          return finish(Lost);
        hit();
      }
      break;
    case Kind::Pump: // left, right, left, right
      if (button >= 0 && button / 2 == target) {
        target = 1 - target;
        hit();
      }
      break;
    case Kind::Stop: {
      constexpr int range = ShaftBottom - ShaftTop;
      const float trips = age / (limit * 0.34f);
      const float there = fmodf(trips, 2);
      lift = ShaftBottom - range * (there > 1 ? 2 - there : there);
      if (button >= 0)
        finish(fabsf(lift - target) <= tolerance() ? Won : Lost);
      break;
    }
    case Kind::Shake:
      meter += fmaxf(0, in.jolt - 0.45f) * dt * 0.5f / (1 + 0.2f * level);
      if (meter >= 1)
        finish(Won);
      break;
    case Kind::Still:
      // Allow half a second to settle down after the previous game.
      if (age < 500)
        break;
      meter = in.jolt > 0.5f ? meter + dt : 0;
      if (button >= 0 || meter > 0.03f)
        finish(Lost);
      break;
    case Kind::Blow:
      if (in.loud)
        meter += dt;
      if (count < goal && meter >= CandleSeconds * (count + 1))
        hit();
      break;
    case Kind::Flip: // over, then back so the screen can be seen
      if (target < 0 && in.facing < -0.3f) {
        target = 1;
      } else if (target > 0 && in.facing > 0.55f) {
        target = -1;
        hit();
      }
      break;
    case Kind::Turn:
      angle += in.spin * dt;
      meter = fabsf(angle - target) <= tolerance() ? meter + dt : 0;
      if (meter >= 0.25f)
        finish(Won);
      break;
    default:
      break;
  }
  if (age >= limit)
    finish(kind == Kind::Dodge || kind == Kind::Still ? Won : Lost);
}

void Session::start(uint32_t seed, uint32_t kinds) {
  *this = {};
  random = Random(seed);
  enabled = kinds;
  lives = MaxLives;
  last = Kind::Count;
  next();
}

float Session::speed() const { return fminf(1.9f, 1 + 0.075f * (score / 4)); }

void Session::next() {
  // Deal every game once before any repeats, and never twice in a row.
  if (!left) {
    for (int i = 0; i < KindCount; ++i) {
      if (enabled & (1u << i))
        bag[left++] = i;
    }
  }
  int pick = random.below(left);
  if (left > 1 && static_cast<Kind>(bag[pick]) == last)
    pick = (pick + 1) % left;
  last = static_cast<Kind>(bag[pick]);
  bag[pick] = bag[--left];

  const int level = score < 8 ? 0 : score < 20 ? 1 : 2;
  round.start(last, level, speed(), random);
  // A command nobody has seen yet takes longer to read.
  readyMs = seen & maskOf(last) ? 1500 / speed() : 1900;
  seen |= maskOf(last);
  phase = Ready;
  phaseMs = 0;
}

void Session::step(const Input &input, uint32_t ms) {
  phaseMs += ms;
  if (phase == Ready && phaseMs >= readyMs) {
    phase = Playing;
    phaseMs = 0;
  } else if (phase == Playing) {
    round.step(input, ms);
    if (round.result == Round::Running)
      return;
    phase = Outcome;
    phaseMs = 0;
    ++played;
    faster = bonusLife = false;
    if (round.result == Round::Lost) {
      --lives;
      return;
    }
    const float before = speed();
    ++score;
    faster = speed() > before;
    if (score % 12 == 0 && lives < MaxLives) {
      ++lives;
      bonusLife = true;
    }
  } else if (phase == Outcome && phaseMs >= 750) {
    if (lives)
      next();
    else
      phase = Over;
  }
}
}
