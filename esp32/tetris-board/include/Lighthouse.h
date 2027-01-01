#pragma once

#include <math.h>
#include <stdint.h>
#include "Random.h"

// Row out from the lighthouse at night, look around for people, bring them home.
// Everything here is free of drawing and hardware so tests can play it.
namespace Lighthouse {
constexpr float Pi = 3.14159265f;

// Meters east and north of the lighthouse. Angles are radians clockwise from north.
struct Vec {
  float x, z;
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.z - b.z}; }
inline Vec operator*(Vec a, float s) { return {a.x * s, a.z * s}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.z * b.z; }
inline float length(Vec a) { return sqrtf(dot(a, a)); }
inline float distance(Vec a, Vec b) { return length(a - b); }
inline Vec toward(float angle) { return {sinf(angle), cosf(angle)}; }
inline float bearing(Vec a) { return atan2f(a.x, a.z); }
float wrap(float angle); // to -Pi..Pi

constexpr int StoryNights = 8, Endless = StoryNights;
constexpr int LastNight = StoryNights - 1;
constexpr int Seats = 3, MaxHull = 3;
constexpr int MaxSouls = 6, MaxRocks = 60, MaxPlanks = 4;
constexpr int MaxLurkers = 3, MaxFalse = 4, MaxSleepers = 14;
constexpr float SeaRadius = 62, DockRange = 9;
// How far the head turns from the bow, and what counts as looking straight at
// something: the middle two thirds of the screen, up to this many meters away.
constexpr float LookLimit = 2.6f, StareHalfWidth = 0.36f, StareRange = 30;

struct Plan {
  const char *name;
  uint8_t souls, reefs, scatter, planks, lurkers, falseLights, sleepers;
  uint8_t sight, farthest; // meters
  uint16_t hold;           // seconds people last in the water, or 0 for all night
  bool fog, storm;
  uint32_t seed;
};
extern const Plan plans[StoryNights + 1];

// Everyone who can be rescued in the story, numbered across all nights.
struct Person {
  const char *name, *words; // up to 8 and 16 characters
};
constexpr int PeopleCount = 32;
extern const Person people[PeopleCount];
int firstPerson(int night);

struct Input {
  bool held[4], pressed[4]; // left forward, left back, right forward, right back
  float turn;               // degrees per second, positive to the right
  bool horn;
};

struct Oar {
  float phase; // 0 at rest, then 0 to 1 through a stroke
  int way;     // 1 forward, -1 back
  float power;
  bool queued; // the next stroke was timed well
  static constexpr float PullEnds = 0.6f;
  bool pulling() const { return phase > 0 && phase < PullEnds; }
};

struct Rock {
  Vec at;
  float radius, height;
  uint8_t shape;
};

struct Soul {
  enum State : uint8_t { Nobody, Waiting, Aboard, Saved, Taken };
  Vec at;
  State state;
  uint8_t who, seat;
  float boarding;  // seconds spent alongside
  float hearsIn;   // seconds until the horn reaches them, or negative
  float answering; // seconds left of shouting back
  float known;     // seconds left on the compass
};

struct Lurker { // two eyes that only come closer while nobody looks
  enum State : uint8_t { Away, Stalking, Fleeing };
  Vec at;
  State state;
  float timer, fear, roused;
  bool watched;
};

struct FalseLight { // looks like a castaway, but never waves or answers
  enum State : uint8_t { Away, Luring, Exposed };
  Vec at;
  State state;
  float timer, doubt;
  float known; // on the compass too, until the horn goes unanswered
  bool watched;
};

struct Sleeper { // must not hear oars or the horn
  Vec at;
  float wake, rest;
};

struct Slam { // a tentacle coming down where the boat was
  Vec at, from;
  float time; // 0 when idle
  static constexpr float Falls = 2.5f, Ends = 3.1f, Reach = 2.1f;
};

struct Wave { // storm wave that must be met with the bow or stern
  float from;  // the bearing it comes from
  float ahead; // meters until it arrives, negative once past
  float wait;
  bool on, struck;
};

struct Eye { // the last night
  enum State : uint8_t { None, Closed, Open, Hurt, Dying, Gone };
  Vec at;
  State state;
  float timer, anger;
  float wide; // 0 to 1 as it is stared at. Only a wide open eye can be hurt.
  int wounds;
  bool watched;
  static constexpr int Wounds = 4;
  float opensFor() const { return 7 - 0.6f * wounds; }
  bool ready() const { return state == Open && wide >= 1; }
};

enum class Say : uint8_t {
  Nothing, Aboard, BoatFull, Home, Snatched, Bitten, Crash, Drenched, Struck,
  Tiring, Lost, Mended, HullFine, WaveComes, EdgeOfSea, Exposed, EyeOpens, EyeHurts,
  EyeDies, Relit
};

struct Game {
  enum Phase : uint8_t { Rowing, Sinking, Dawn, Over };

  void start(int night, uint32_t seed);
  void step(const Input &in, uint32_t ms);

  // Is the viewer looking straight at this place, with nothing in the way?
  bool watching(Vec place, float size) const;
  float sight() const; // how far anything can be seen now
  float viewAngle() const { return heading + look; }
  // The sleeper closest to waking, 0 to 1, among those near enough to matter.
  float stirring() const;
  int aboard() const;
  int waiting() const;
  int needed() const; // souls to save to pass the night
  bool passed() const { return saved >= needed(); }
  int stars() const;
  uint8_t savedMask() const; // by position in the night's list of people
  bool docked() const;
  bool towerLit() const { return eye.state == Eye::None || relit; }
  // The nearest hunting lurker close enough for anyone aboard to notice.
  const Lurker *threat() const;

  int night;
  Plan plan;
  Phase phase;
  uint32_t ageMs, phaseMs;

  Vec boat, velocity;
  float heading, turning;
  Oar oars[2];
  float look; // which way the viewer faces, from the bow
  float hold; // seconds left for the people in the water
  float goesUnder; // seconds until the next one is lost, once hold is 0
  float moon; // the bearing it hangs at
  int hull, saved, taken, hits;
  float shield, jolt;  // seconds safe after a hit, and of screen shake
  float hornWait, horn; // seconds until it can sound again, and of sound left
  float tower;         // direction of the lighthouse's own beam
  float flash;         // 1 as that beam or lightning passes, fading to 0
  bool lightning, relit;
  float jaws;          // seconds left of being bitten
  float resting;       // seconds spent at the dock with nothing left to do
  Vec wind;

  Rock rocks[MaxRocks];
  int rockCount;
  Soul souls[MaxSouls];
  Vec planks[MaxPlanks];
  bool plankThere[MaxPlanks];
  Lurker lurkers[MaxLurkers];
  FalseLight falseLights[MaxFalse];
  Sleeper sleepers[MaxSleepers];
  Slam slams[2];
  Wave wave;
  Eye eye;

  Say said;
  uint8_t about; // the person it concerns
  float saidFor; // seconds since

private:
  void build();
  bool clearOf(Vec place, float room) const;
  bool find(Vec &place, float nearest, float farthest, float room);
  void addRock(Vec at, float radius, float height);
  float chance() { return dice.below(10000) * 0.0001f; }
  float between(float low, float high) { return low + (high - low) * chance(); }
  void say(Say what, int who = 0);
  void row(const Input &in, float dt);
  void collide();
  void stepLook(const Input &in, float dt);
  void stepPlanks();
  void stepHold(float dt);
  void stepTower(float dt);
  void stepHorn(bool sounded, float dt);
  void stepSouls(float dt);
  void stepLurkers(float dt);
  void stepFalseLights(float dt);
  void stepSleepers(float dt);
  void stepSlams(float dt);
  void stepStorm(float dt);
  void stepEye(float dt);
  void stepEndless();
  void slam(Vec from);
  void hurt(Say how, bool grabs);
  void placeSoul(Soul &soul, int who);
  float danger() const; // the story's night, or how far the long night has gone
  void end(Phase next);

  Random dice;
  float boltWait;
  int growth; // Endless: how many times it has become harder
};
}
