#include "Lighthouse.h"

namespace Lighthouse {
// Each night adds one thing to learn. Endless brings them back one by one.
//   name     people, reefs, scattered rocks, planks, eyes, false lights, sleepers,
//            sight, farthest person, hold, fog, storm, seed
const Plan plans[StoryNights + 1] = {
    {"FIRST CALL", 3, 0, 12, 1, 0, 0, 0, 80, 32, 0, false, false, 11},
    {"THE TEETH", 4, 4, 16, 2, 0, 0, 0, 80, 46, 200, false, false, 24},
    {"EYES", 4, 1, 16, 2, 1, 0, 0, 80, 46, 210, false, false, 37},
    {"FOG", 4, 2, 14, 2, 1, 0, 0, 15, 42, 240, true, false, 41},
    {"FALSE HOPE", 5, 1, 16, 2, 2, 4, 0, 80, 48, 230, false, false, 58},
    {"STORM", 5, 2, 14, 3, 2, 1, 0, 50, 50, 290, false, true, 63},
    {"SLEEPERS", 6, 0, 14, 3, 1, 1, 14, 80, 50, 270, false, false, 72},
    {"LIGHTS OUT", 1, 1, 12, 4, 1, 0, 0, 80, 40, 0, false, false, 85},
    {"LONG NIGHT", 4, 2, 16, 3, 0, 0, 0, 80, 48, 120, false, false, 0},
};

const Person people[PeopleCount] = {
    {"TOM", "I heard the oars"},     {"ADA", "My hands are ice"},
    {"BISCUIT", "Woof! Woof!"},

    {"PIKE", "Bad rocks, these"},    {"NELL", "Mind the teeth"},
    {"JONAS", "Not a whale then"},   {"FR COLE", "Bless this boat"},

    {"IVY", "It followed us"},       {"REMY", "Never look away"},
    {"MRS FINN", "Where is Finn?"},  {"FINN", "Is Mum alive?"},

    {"HOB", "I heard the horn"},     {"LOTTE", "Is that a boat?"},
    {"CAPT ROE", "Last one aboard"}, {"MOUSER", "Meow."},

    {"EDDA", "I kept waving"},       {"SIMON", "They don't wave"},
    {"PRU", "Don't trust them"},     {"OTTO", "Are you real?"},
    {"WREN", "I am real! Here!"},

    {"GUS", "Bow to the waves"},     {"MARTA", "I lost my shoes"},
    {"BLYTHE", "We had a piano"},    {"KNUT", "Seen worse"},
    {"DOT", "Again! Again!"},

    {"ABEL", "Shh. Oars up."},     {"CORA", "Don't wake them"},
    {"SILAS", "Arms. Only arms."},   {"MAY", "Let it glide"},
    {"JORY", "It has one eye"},      {"PELL", "The Keeper lives"},

    {"KEEPER", "Now, the light."},
};

namespace {
constexpr float BoatRadius = 0.8f, TowerRadius = 5;
constexpr float Thrust = 1.45f, Drag = 0.55f, SideDrag = 1.7f;
constexpr float TurnThrust = 2.5f, TurnDrag = 2.3f;
constexpr float StrokeTime = 0.72f;
constexpr float SafeSpeed = 1.5f; // slower bumps do no harm
constexpr float BoardRange = 3.4f, BoardSpeed = 1.9f, BoardTime = 0.5f;
constexpr float TowerTurn = 2 * Pi / 9; // one sweep every nine seconds
constexpr float LurkerBite = 2.0f, FalseBite = 4.2f;
constexpr float SleeperHears = 9; // meters, for oars
constexpr float HoldPerRescue = 20; // seconds that hope gives everybody else

float clamp(float v, float low, float high) { return fminf(high, fmaxf(low, v)); }
void fade(float &v, float amount) { v = fmaxf(0, v - amount); }
}

float wrap(float angle) {
  while (angle > Pi)
    angle -= 2 * Pi;
  while (angle < -Pi)
    angle += 2 * Pi;
  return angle;
}

int firstPerson(int night) {
  int first = 0;
  for (int i = 0; i < night && i < StoryNights; ++i)
    first += plans[i].souls;
  return first;
}

// ---- Making the sea ----

void Game::start(int which, uint32_t seed) {
  *this = {};
  night = which;
  plan = plans[which];
  dice = Random(plan.seed ? plan.seed : seed);
  for (int i = 0; i < 8; ++i)
    dice.below(2); // similar seeds start out alike
  hold = plan.hold;
  hull = MaxHull;
  hornWait = 0.5f;
  build();
}

bool Game::clearOf(Vec place, float room) const {
  if (length(place) < TowerRadius + 5 + room || distance(place, boat) < 3 + room)
    return false;
  for (int i = 0; i < rockCount; ++i) {
    if (distance(place, rocks[i].at) < rocks[i].radius + room)
      return false;
  }
  for (const Soul &s : souls) {
    if (s.state == Soul::Waiting && distance(place, s.at) < 3 + room)
      return false;
  }
  return true;
}

bool Game::find(Vec &place, float nearest, float farthest, float room) {
  for (int tries = 0; tries < 60; ++tries) {
    // The square root spreads places evenly instead of crowding the middle.
    const float inner = nearest / farthest;
    place = toward(between(-Pi, Pi)) *
            (farthest * sqrtf(between(inner * inner, 1)));
    if (clearOf(place, room))
      return true;
  }
  return false;
}

void Game::addRock(Vec at, float radius, float height) {
  if (rockCount < MaxRocks)
    rocks[rockCount++] = {at, radius, height, uint8_t(dice.below(256))};
}

void Game::placeSoul(Soul &soul, int who) {
  soul = {};
  soul.who = who;
  soul.hearsIn = -1;
  soul.state = Soul::Waiting;
}

void Game::build() {
  const bool last = night == LastNight;
  const float start = between(-Pi, Pi);
  heading = last ? wrap(start + Pi) : start;
  boat = toward(start) * (last ? 44 : 10.5f);
  tower = wrap(start + 2);
  moon = wrap(heading + 0.3f);

  // The first night's people are all out in front. Later they are everywhere,
  // at evenly spread angles so that no trip covers the whole sea.
  const float spread = night == 0 ? 1.7f : 2 * Pi;
  for (int i = 0; i < plan.souls; ++i) {
    placeSoul(souls[i], night == Endless ? dice.below(PeopleCount - 1) : firstPerson(night) + i);
    const float across = (i + between(0.25f, 0.75f)) / plan.souls - 0.5f;
    const float depth = plan.souls > 1 ? float((i * 2 + 1) % plan.souls) / (plan.souls - 1) : 1;
    souls[i].at = toward(start + spread * across) *
                  (22 + (plan.farthest - 22) * clamp(depth + between(-0.12f, 0.12f), 0, 1));
  }
  if (last) {
    souls[0].state = Soul::Nobody; // appears after the fight
    plan.lurkers = 0;              // joins in halfway through it
    eye.state = Eye::Closed;
    eye.at = toward(start) * 14;
    eye.timer = 7;
  }

  // Reefs: rows of rocks too close together to row through. Each stands
  // between the lighthouse and somebody, and has to be rowed around.
  for (int reef = 0; reef < plan.reefs; ++reef) {
    const Soul &hidden = souls[reef % plan.souls];
    const Vec behind = last ? boat : hidden.at;
    const float radius = clamp(length(behind) * between(0.6f, 0.72f), 16, 40);
    const float middle = bearing(behind) + between(-0.35f, 0.35f);
    const int count = 5 + dice.below(4);
    for (int i = 0; i < count; ++i) {
      const float along = (i - (count - 1) * 0.5f) * 4.1f / radius;
      const Vec at = toward(middle + along) * (radius + between(-0.8f, 0.8f));
      const float size = between(1.5f, 2.2f);
      bool free = distance(at, boat) > size + 6 && length(at) > TowerRadius + 7;
      for (const Soul &s : souls)
        free = free && (s.state != Soul::Waiting || distance(at, s.at) > size + 4.5f);
      if (free)
        addRock(at, size, size * between(1.3f, 2.6f));
    }
  }
  for (int i = 0; i < plan.scatter; ++i) {
    const float size = between(1, 3.2f);
    Vec at;
    if (find(at, 15, SeaRadius - 4, size + 3.2f)) // always room to pass between
      addRock(at, size, size * between(1.1f, 2.4f));
  }

  for (int i = 0; i < plan.planks; ++i)
    plankThere[i] = find(planks[i], 18, plan.farthest + 4, 2);
  for (int i = 0; i < plan.falseLights; ++i) {
    FalseLight &f = falseLights[i];
    if (find(f.at, 18, plan.farthest, 6))
      f.state = FalseLight::Luring;
  }
  for (int i = 0; i < plan.sleepers; ++i) {
    Sleeper &s = sleepers[i];
    // Two guard each of the first people. The rest lie anywhere.
    const Soul &guarded = souls[i / 2 % plan.souls];
    if (i < 2 * 4)
      s.at = guarded.at + toward(bearing(boat - guarded.at) + (i % 2 ? 0.75f : -0.75f)) *
                              between(7, 9);
    else if (!find(s.at, 17, plan.farthest, 5))
      s.at = {0, SeaRadius + 30};
  }
  for (Lurker &l : lurkers)
    l.timer = 9 + between(0, 5);
  wave.wait = 14;
  boltWait = 6;
  wind = toward(between(-Pi, Pi)) * (plan.storm ? 0.35f : 0);
}

// ---- What the player can know ----

float Game::sight() const {
  // The tower's beam cuts through the fog for a moment as it passes.
  return plan.sight + (plan.fog ? 16 * flash : 0);
}

bool Game::watching(Vec place, float size) const {
  const Vec to = place - boat;
  const float far = length(to);
  if (far > fminf(sight(), StareRange))
    return false;
  if (far < 1)
    return true;
  if (fabsf(wrap(bearing(to) - viewAngle())) > StareHalfWidth + size / far)
    return false;
  const Vec along = to * (1 / far);
  for (int i = 0; i < rockCount; ++i) {
    const Vec r = rocks[i].at - boat;
    const float ahead = dot(r, along);
    if (ahead > 0 && ahead < far - size - rocks[i].radius * 0.5f &&
        fabsf(r.x * along.z - r.z * along.x) < rocks[i].radius * 0.75f)
      return false;
  }
  return true;
}

int Game::aboard() const {
  int n = 0;
  for (const Soul &s : souls)
    n += s.state == Soul::Aboard;
  return n;
}

int Game::waiting() const {
  int n = 0;
  for (const Soul &s : souls)
    n += s.state == Soul::Waiting;
  return n;
}

int Game::needed() const { return night == Endless ? 0 : (plan.souls * 3 + 4) / 5; }

int Game::stars() const {
  if (!passed())
    return 0;
  return 1 + (saved == plan.souls) + (saved == plan.souls && hits == 0);
}

uint8_t Game::savedMask() const {
  uint8_t mask = 0;
  for (int i = 0; i < MaxSouls; ++i)
    mask |= (souls[i].state == Soul::Saved) << i;
  return mask;
}

bool Game::docked() const { return length(boat) < DockRange && length(velocity) < 1.6f; }

const Lurker *Game::threat() const {
  // Passengers keep watch, so they notice trouble much earlier.
  float nearest = aboard() ? 21 : 11;
  const Lurker *found = nullptr;
  for (const Lurker &l : lurkers) {
    const float far = distance(l.at, boat);
    if (l.state == Lurker::Stalking && far < nearest) {
      nearest = far;
      found = &l;
    }
  }
  return found;
}

float Game::stirring() const {
  float most = 0;
  for (int i = 0; i < plan.sleepers; ++i)
    if (sleepers[i].rest <= 0 && distance(sleepers[i].at, boat) < 22)
      most = fmaxf(most, sleepers[i].wake);
  return most;
}

float Game::danger() const { return night == Endless ? 1 + growth : night; }

// ---- Playing ----

void Game::say(Say what, int who) {
  said = what;
  about = who;
  saidFor = 0;
}

void Game::end(Phase next) {
  phase = next;
  phaseMs = 0;
}

void Game::hurt(Say how, bool grabs) {
  if (shield > 0 || phase != Rowing)
    return;
  shield = 2.2f;
  jolt = 0.6f;
  ++hits;
  if (grabs) {
    for (Soul &s : souls) {
      if (s.state == Soul::Aboard) {
        s.state = Soul::Taken;
        ++taken;
        say(Say::Snatched, s.who);
        return;
      }
    }
  }
  say(how);
  if (--hull == 0)
    end(Sinking);
}

void Game::row(const Input &in, float dt) {
  const Vec ahead = toward(heading), right = {ahead.z, -ahead.x};
  float push = 0, twist = 0;
  for (int side = 0; side < 2; ++side) {
    Oar &oar = oars[side];
    const bool forward = in.held[side * 2], back = in.held[side * 2 + 1];
    const bool tapped = in.pressed[side * 2] || in.pressed[side * 2 + 1];
    const int way = forward == back ? 0 : forward ? 1 : -1; // both at once is no stroke
    if (oar.phase > 0) {
      // Tapping as the blade comes back, instead of holding, pulls harder.
      if (tapped && oar.phase > Oar::PullEnds)
        oar.queued = true;
      oar.phase += dt / StrokeTime;
      if (oar.phase >= 1)
        oar.phase = 0;
    }
    if (oar.phase == 0 && (way || oar.queued)) {
      oar.power = oar.queued ? 1.35f : 1;
      if (way)
        oar.way = way;
      oar.queued = false;
      oar.phase = 0.001f;
    }
    if (oar.pulling()) {
      push += oar.way * oar.power;
      twist += oar.way * oar.power * (side ? -1 : 1); // the left oar turns right
    }
  }
  const float load = 1 / (1 + 0.09f * aboard());
  turning += (twist * TurnThrust * load - turning * TurnDrag) * dt;
  heading = wrap(heading + turning * dt);

  float forward = dot(velocity, ahead), sideways = dot(velocity, right);
  forward += (push * Thrust * load - forward * Drag) * dt;
  sideways -= sideways * SideDrag * dt; // the keel stops the boat sliding
  velocity = ahead * forward + right * sideways;
  boat = boat + (velocity + wind) * dt;

  const float out = length(boat);
  if (out > SeaRadius) {
    velocity = velocity - boat * ((out - SeaRadius) * 0.9f / out * dt * 4);
    if (out > SeaRadius + 2 && (said != Say::EdgeOfSea || saidFor > 6))
      say(Say::EdgeOfSea);
  }
}

void Game::collide() {
  auto bump = [this](Vec at, float radius, bool sharp) {
    const Vec away = boat - at;
    const float far = length(away), room = radius + BoatRadius;
    if (far >= room || far < 0.01f)
      return;
    const Vec normal = away * (1 / far);
    boat = at + normal * room;
    const float speed = -dot(velocity, normal);
    if (speed <= 0)
      return;
    velocity = velocity + normal * (speed * 1.4f);
    if (sharp && speed > SafeSpeed)
      hurt(Say::Crash, false);
    else if (speed > 0.6f)
      jolt = fmaxf(jolt, 0.15f);
  };
  bump({0, 0}, TowerRadius, false);
  for (int i = 0; i < rockCount; ++i)
    bump(rocks[i].at, rocks[i].radius, true);
}

void Game::stepLook(const Input &in, float dt) {
  // The head turns about twice as far as the board, so wrists can cover
  // everything from the bow round to the stern.
  look = clamp(look + in.turn * 2.2f * dt * Pi / 180, -LookLimit, LookLimit);
  // Facing roughly forward and holding still, the view settles on the bow. This
  // hides the drift of the sensor and of tired hands.
  if (fabsf(look) < 0.2f && fabsf(in.turn) < 5)
    look -= look * fminf(1, dt * 0.9f);
}

void Game::stepPlanks() {
  for (int i = 0; i < MaxPlanks; ++i) {
    if (!plankThere[i] || distance(planks[i], boat) > 2.8f)
      continue;
    if (hull < MaxHull) {
      plankThere[i] = false;
      ++hull;
      say(Say::Mended);
    } else if (saidFor > (said == Say::HullFine ? 8 : 3)) {
      say(Say::HullFine); // they float here until they are needed
    }
  }
}

// The people in the water cannot wait forever.
void Game::stepHold(float dt) {
  if (!plan.hold || !waiting())
    return;
  const float before = hold, low = plan.hold * 0.3f;
  fade(hold, dt);
  if (before > low && hold <= low)
    say(Say::Tiring);
  if (hold > 0) {
    goesUnder = 4;
    return;
  }
  if ((goesUnder -= dt) > 0)
    return;
  goesUnder = 9;
  Soul *farthest = nullptr;
  for (Soul &s : souls)
    if (s.state == Soul::Waiting &&
        (!farthest || distance(s.at, boat) > distance(farthest->at, boat)))
      farthest = &s;
  farthest->state = Soul::Taken;
  ++taken;
  say(Say::Lost, farthest->who);
}

void Game::stepTower(float dt) {
  fade(flash, dt / 0.9f);
  if (flash == 0)
    lightning = false;
  if (!towerLit())
    return;
  const float before = wrap(bearing(boat) - tower);
  tower = wrap(tower + TowerTurn * dt);
  const float after = wrap(bearing(boat) - tower);
  if (before > 0 && after <= 0 && before < 1) {
    flash = 1;
    lightning = false;
  }
}

void Game::stepHorn(bool sounded, float dt) {
  fade(hornWait, dt);
  fade(horn, dt);
  if (!sounded || hornWait > 0)
    return;
  hornWait = 4.5f;
  horn = 0.9f;
  // The sound takes time to cross the water, so near people answer first.
  for (Soul &s : souls) {
    if (s.state == Soul::Waiting)
      s.hearsIn = 0.3f + distance(s.at, boat) / 28;
  }
  for (Lurker &l : lurkers) {
    l.roused = 5;
    if (l.state == Lurker::Away)
      l.timer = fminf(l.timer, 4);
  }
  for (Sleeper &s : sleepers) {
    if (distance(s.at, boat) < 22)
      s.wake += 0.55f;
  }
  for (FalseLight &f : falseLights)
    f.known = 0; // no answer
  if (eye.state == Eye::Closed && distance(eye.at, boat) < 26)
    eye.anger = 1; // it only lashes out
  if (eye.ready() && eye.watched) {
    jolt = 0.5f;
    eye.wide = 0;
    if (++eye.wounds == Eye::Wounds) {
      eye.state = Eye::Dying;
      eye.timer = 5;
      say(Say::EyeDies);
      return;
    }
    if (eye.wounds == 2) {
      plan.lurkers = 1;
      lurkers[0].timer = 6;
    }
    eye.state = Eye::Hurt;
    eye.timer = 1.8f;
    say(Say::EyeHurts);
  }
}

void Game::stepSouls(float dt) {
  const bool slow = length(velocity) < BoardSpeed;
  for (Soul &s : souls) {
    if (s.state == Soul::Waiting) {
      fade(s.answering, dt);
      fade(s.known, dt);
      if (watching(s.at, 0.7f))
        s.known = fmaxf(s.known, 12);
      if (s.hearsIn >= 0) {
        s.hearsIn -= dt;
        if (s.hearsIn < 0) {
          s.answering = 3.2f;
          s.known = 25;
        }
      }
      if (distance(s.at, boat) > BoardRange) {
        s.boarding = 0;
      } else if (aboard() == Seats) {
        if (said != Say::BoatFull || saidFor > 5)
          say(Say::BoatFull);
      } else if (slow && (s.boarding += dt) >= BoardTime) {
        s.seat = 0;
        for (int i = 0; i < MaxSouls; ++i) // the first free one
          if (souls[i].state == Soul::Aboard && souls[i].seat == s.seat)
            ++s.seat, i = -1;
        s.state = Soul::Aboard;
        say(Say::Aboard, s.who);
      }
    }
  }
  if (!docked()) {
    resting = 0;
    return;
  }
  bool unloading = false;
  for (Soul &s : souls) {
    if (s.state != Soul::Aboard)
      continue;
    unloading = true;
    if ((s.boarding -= dt * 0.8f) <= 0) {
      s.state = Soul::Saved;
      ++saved;
      say(Say::Home, s.who);
      hold = fminf(plan.hold, hold + fmaxf(HoldPerRescue - growth, 10));
      if (night == Endless && saved % 4 == 0 && hull < MaxHull)
        ++hull;
    }
    break; // one at a time
  }
  if (unloading) {
    resting = 0;
  } else if (night == LastNight) {
    if (saved) {
      relit = true;
      say(Say::Relit);
      end(Dawn);
    }
  } else if (night != Endless && !waiting()) {
    end(Dawn);
  } else if (night != Endless && passed() && (resting += dt) >= 4) {
    end(Dawn); // enough for tonight
  }
}

void Game::stepLurkers(float dt) {
  for (int i = 0; i < plan.lurkers; ++i) {
    Lurker &l = lurkers[i];
    const bool wasWatched = l.watched;
    l.watched = false;
    fade(l.roused, dt);
    const Vec to = boat - l.at;
    const float far = length(to);
    switch (l.state) {
      case Lurker::Away:
        if ((l.timer -= dt) > 0 || docked())
          break;
        // Surfaces off to one side, sometimes behind, never straight ahead.
        l.at = boat + toward(viewAngle() + (dice.below(2) ? 1 : -1) * between(0.9f, 2.4f)) * 27;
        l.state = Lurker::Stalking;
        l.fear = 0;
        l.timer = between(0, 6);
        break;
      case Lurker::Stalking: {
        l.timer += dt;
        l.watched = watching(l.at, 0.9f);
        if (l.watched) {
          l.fear += dt / (1.3f + 0.05f * danger());
          if (l.fear >= 1) {
            l.state = Lurker::Fleeing;
            l.timer = 1.4f;
          }
          break;
        }
        // Looking away before it breaks only makes it angry.
        if (wasWatched && l.fear > 0.2f)
          l.roused = fmaxf(l.roused, 1.6f);
        fade(l.fear, dt * 0.3f);
        const float speed = l.roused > 0 ? 4 : 2.3f + 0.1f * danger();
        const Vec on = to * (1 / far), across = {on.z, -on.x};
        l.at = l.at + on * (speed * dt) + across * (1.3f * sinf(l.timer * 1.7f) * dt);
        if (length(l.at) < DockRange + 2) { // keeps away from the lighthouse
          l.state = Lurker::Fleeing;
          l.timer = 1;
        } else if (far < LurkerBite) {
          jaws = 0.9f;
          hurt(Say::Bitten, true);
          l.state = Lurker::Fleeing;
          l.timer = 0.4f;
        }
        break;
      }
      case Lurker::Fleeing:
        l.at = l.at - to * (3 * dt / fmaxf(far, 0.1f));
        if ((l.timer -= dt) <= 0) {
          l.state = Lurker::Away;
          l.timer = between(8, 14) - fminf(danger(), 12) * 0.4f;
        }
        break;
    }
  }
}

void Game::stepFalseLights(float dt) {
  for (int i = 0; i < plan.falseLights; ++i) {
    FalseLight &f = falseLights[i];
    f.watched = false;
    fade(f.known, dt);
    if (f.state == FalseLight::Luring) {
      const float far = distance(f.at, boat);
      f.watched = watching(f.at, 0.7f);
      if (f.watched)
        f.known = fmaxf(f.known, 12);
      f.watched &= far < 20; // close enough to see its face
      f.doubt = f.watched ? f.doubt + dt : fmaxf(0, f.doubt - dt * 0.4f);
      if (far < FalseBite) {
        jaws = 1.1f;
        hurt(Say::Bitten, true);
        f.state = FalseLight::Away;
        f.timer = between(20, 35);
      } else if (f.doubt > 2.4f) { // stare long enough and it gives itself away
        f.state = FalseLight::Exposed;
        f.timer = 1.6f;
        say(Say::Exposed);
      }
    } else if ((f.timer -= dt) <= 0) {
      if (f.state == FalseLight::Exposed) {
        f.state = FalseLight::Away;
        f.timer = between(25, 45);
      } else if (find(f.at, 18, plan.farthest, 6) && distance(f.at, boat) > 24) {
        f.state = FalseLight::Luring;
        f.doubt = f.known = 0;
      } else {
        f.timer = 2;
      }
    }
  }
}

void Game::slam(Vec from) {
  for (Slam &s : slams) {
    if (s.time > 0)
      continue;
    s.time = 0.001f;
    s.at = boat + velocity * 2.4f; // where it will be if nothing changes
    const Vec back = from - s.at;
    const float far = fmaxf(length(back), 0.1f);
    s.from = s.at + back * (fminf(far, 6) / far);
    say(Say::Struck);
    return;
  }
}

void Game::stepSleepers(float dt) {
  float splash = 0; // 1 for both oars held
  for (const Oar &oar : oars)
    splash += oar.pulling() ? oar.power * 0.5f : 0;
  for (int i = 0; i < plan.sleepers; ++i) {
    Sleeper &s = sleepers[i];
    const float far = distance(s.at, boat);
    if (s.rest > 0) {
      s.rest -= dt;
      s.wake = 0;
      continue;
    }
    if (splash > 0 && far < SleeperHears)
      s.wake += splash * (1 - far / SleeperHears) * 2.2f * dt;
    else
      fade(s.wake, dt * 0.2f);
    if (far < 2.2f)
      s.wake = 1; // rowed right into it
    if (s.wake >= 1) {
      s.rest = 7;
      if (far < 24)
        slam(s.at);
    }
  }
}

void Game::stepSlams(float dt) {
  for (Slam &s : slams) {
    if (s.time <= 0)
      continue;
    const bool above = s.time < Slam::Falls;
    s.time += dt;
    if (above && s.time >= Slam::Falls) {
      jolt = fmaxf(jolt, 0.4f);
      if (distance(s.at, boat) < Slam::Reach)
        hurt(Say::Drenched, false);
    }
    if (s.time >= Slam::Ends)
      s.time = 0;
  }
}

void Game::stepStorm(float dt) {
  if (!plan.storm) {
    wave.on = false;
    return;
  }
  if ((boltWait -= dt) <= 0) {
    boltWait = between(6, 13);
    flash = 1;
    lightning = true;
  }
  if (!wave.on) {
    if (docked() || (wave.wait -= dt) > 0)
      return;
    wave.on = true;
    wave.struck = false;
    wave.ahead = 48;
    // Often from the side, so there is a turn to make.
    wave.from = wrap(heading + (dice.below(2) ? 1 : -1) * between(0.5f, 1.7f));
    say(Say::WaveComes);
    return;
  }
  const float before = wave.ahead;
  wave.ahead -= (7.5f + dot(velocity, toward(wave.from))) * dt;
  if (before > 0 && wave.ahead <= 0 && length(boat) > DockRange) {
    // Along the boat it lifts the bow. Across the boat it comes over the side.
    if (fabsf(sinf(wave.from - heading)) > 0.72f) {
      wave.struck = true;
      velocity = velocity - toward(wave.from) * 2.5f;
      hurt(Say::Drenched, false);
    } else {
      jolt = fmaxf(jolt, 0.2f);
    }
  }
  if (wave.ahead < -16) {
    wave.on = false;
    wave.wait = between(13, 21);
  }
}

void Game::stepEye(float dt) {
  if (eye.state == Eye::None || eye.state == Eye::Gone)
    return;
  const float far = distance(eye.at, boat);
  eye.watched = watching(eye.at, 2);
  eye.timer -= dt;
  if (far < 7.5f && eye.state != Eye::Dying) { // shoves the boat away
    velocity = velocity + (boat - eye.at) * (6 * dt / fmaxf(far, 0.1f));
    eye.anger = fmaxf(eye.anger, 0.9f);
  }
  switch (eye.state) {
    case Eye::Closed:
      // It dozes between looks, and feels around for the boat.
      eye.anger += dt * (far < 26 ? 0.14f : 0);
      if (eye.anger >= 1) {
        eye.anger = 0;
        slam(eye.at);
      }
      if (eye.timer <= 0 && far < 23) { // never while out of the horn's reach
        eye.state = Eye::Open;
        eye.timer = eye.opensFor();
        eye.wide = 0;
        say(Say::EyeOpens);
      }
      break;
    case Eye::Open:
      eye.wide = clamp(eye.wide + (eye.watched ? dt / 1.6f : -dt * 0.4f), 0, 1);
      if (eye.timer <= 0) {
        eye.state = Eye::Closed;
        eye.timer = 4;
        slam(eye.at);
      }
      break;
    case Eye::Hurt:
      if (eye.timer <= 0) {
        // Comes up somewhere else around the tower.
        const float turn = (dice.below(2) ? 1 : -1) * between(0.7f, 1.3f);
        eye.at = toward(bearing(eye.at) + turn) * 14;
        eye.state = Eye::Closed;
        eye.timer = 4.5f;
        eye.anger = 0.5f;
        slam(eye.at);
      }
      break;
    case Eye::Dying:
      jolt = fmaxf(jolt, 0.1f);
      if (eye.timer <= 0) {
        eye.state = Eye::Gone;
        plan.lurkers = 0;
        placeSoul(souls[0], firstPerson(night));
        souls[0].at = eye.at;
        souls[0].hearsIn = 0;
      }
      break;
    default:
      break;
  }
}

// The long night: somebody new is always out there, and so is something else.
void Game::stepEndless() {
  if (saved / 3 > growth) {
    ++growth;
    if (growth == 1 || growth == 5 || growth == 9)
      plan.lurkers = plan.lurkers < MaxLurkers ? plan.lurkers + 1 : MaxLurkers;
    if (growth == 2 || growth == 4 || growth == 8)
      ++plan.falseLights;
    if (growth >= 6 && plan.sleepers + 2 <= MaxSleepers) {
      for (int i = 0; i < 2; ++i) {
        Vec at;
        if (find(at, 18, plan.farthest, 5) && distance(at, boat) > 20)
          sleepers[plan.sleepers++].at = at;
      }
    }
    // The weather keeps changing.
    plan.fog = growth % 4 == 3;
    plan.storm = growth % 4 == 1 && growth > 2;
    plan.sight = plan.fog ? 15 : plan.storm ? 50 : 80;
    wind = toward(between(-Pi, Pi)) * (plan.storm ? 0.35f : 0);
    if (plan.hold > 70)
      plan.hold -= 5;
    const int i = dice.below(plan.planks);
    if (!plankThere[i])
      plankThere[i] = find(planks[i], 20, plan.farthest, 2);
  }
  if (hold <= 0)
    return; // nobody new until somebody gets home and gives the rest hope
  for (int i = 0; i < plan.souls; ++i) {
    Soul &s = souls[i];
    if (s.state != Soul::Saved && s.state != Soul::Taken)
      continue;
    Vec at;
    if (find(at, 22, plan.farthest, 3) && distance(at, boat) > 18) {
      int who = dice.below(PeopleCount - 1);
      for (const Soul &other : souls)
        who += other.state != Soul::Nobody && other.who == who;
      placeSoul(s, who % (PeopleCount - 1));
      s.at = at;
    }
  }
}

void Game::step(const Input &in, uint32_t ms) {
  const float dt = ms * 0.001f;
  ageMs += ms;
  phaseMs += ms;
  saidFor += dt;
  fade(jolt, dt);
  fade(jaws, dt);
  if (phase == Rowing) {
    fade(shield, dt);
    row(in, dt);
    collide();
    stepLook(in, dt);
    stepPlanks();
    stepTower(dt);
    stepHorn(in.horn, dt);
    stepHold(dt);
    stepSouls(dt);
    if (phase != Rowing)
      return;
    stepLurkers(dt);
    stepFalseLights(dt);
    stepSleepers(dt);
    stepSlams(dt);
    stepStorm(dt);
    stepEye(dt);
    if (night == Endless)
      stepEndless();
    // Nobody is left to bring home, so there is nothing to wait for.
    if (phase == Rowing && night != LastNight && !waiting() && !aboard() && (night != Endless || hold <= 0))
      end(night != Endless && passed() ? Dawn : Over);
    if (phase == Rowing && night == LastNight && taken)
      end(Over);
  } else if (phase == Sinking) {
    velocity = velocity * fmaxf(0, 1 - dt);
    fade(flash, dt);
    if (phaseMs >= 2600)
      phase = Over;
  } else if (phase == Dawn) {
    stepTower(dt);
    // Drifts off the rocks and turns to face the open sea, to see it at last.
    const Vec out = boat * (1 / fmaxf(length(boat), 1));
    velocity = velocity + (out * 1.1f - velocity) * fminf(1, dt * 0.8f);
    boat = boat + velocity * dt;
    heading = wrap(heading + wrap(bearing(boat) - heading) * fminf(1, dt * 1.3f));
    turning = 0;
    look -= look * fminf(1, dt * 2);
    if (phaseMs >= (night == LastNight ? 11000u : 4200u))
      phase = Over;
  }
}
}
