#include "Lighthouse.h"
#include "App.h"
#include "Icons.h"
#include "MicAudio.h"
#include "Microphone.h"
#include "NightView.h"
#include "Sound.h"
#include "TiltGame.h"
#include "Ui.h"

namespace {
using namespace Lighthouse;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr char BestKey[] = "lhBest";
constexpr int EndlessAfter = 4; // nights to clear before the long one opens

TiltGame flow;
Game game;
MicAudio::LoudnessMeter loudness;
bool listening, record;
uint32_t loudMs, bothRightMs;
int chosen, card; // card: pages left to read before a night begins
uint32_t cardMs;
uint32_t best;
uint8_t stars[StoryNights], met[StoryNights]; // met: who has ever been saved, by night
bool rowed, looked, blown; // what the first night still has to teach
float swept;
uint32_t beatAt; // when the heart last beat

using Sound::Note;
constexpr Note Horn[] = {{330, 330}, {247, 420}};
constexpr Note Heartbeat[] = {{196, 28}, {0, 70}, {165, 36}};
constexpr Note Thud[] = {{220, 20}, {147, 40}};
constexpr Note Thunder[] = {{185, 40}, {123, 50}, {165, 40}, {110, 70}, {139, 50}, {104, 120}};
constexpr Note Boarding[] = {{1319, 60}, {1760, 100}};
constexpr Note Refuse[] = {{392, 70}, {0, 40}, {392, 90}};
constexpr Note Safe[] = {{1568, 70}, {1976, 70}, {2349, 160}};
constexpr Note Bite[] = {{1245, 30}, {415, 40}, {1109, 30}, {311, 50}, {208, 160}};
constexpr Note Crash[] = {{523, 25}, {196, 40}, {330, 25}, {131, 130}};
constexpr Note Swamped[] = {{1047, 30}, {740, 40}, {523, 50}, {370, 60}, {262, 120}};
constexpr Note Warning[] = {{2093, 60}, {0, 50}, {2093, 60}, {0, 50}, {2093, 60}};
constexpr Note Hurry[] = {{1175, 90}, {0, 60}, {880, 140}};
constexpr Note Lost[] = {{1175, 110}, {880, 110}, {587, 110}, {392, 240}};
constexpr Note Repair[] = {{1047, 40}, {1319, 40}, {1568, 40}, {2093, 80}};
constexpr Note Swell[] = {{147, 90}, {175, 90}, {208, 90}, {247, 90}, {294, 160}};
constexpr Note Shriek[] = {{2960, 40}, {2349, 40}, {2960, 40}, {2217, 40}, {1480, 120}};
constexpr Note EyeOpens[] = {{208, 200}, {294, 320}};
constexpr Note EyeDies[] = {{2960, 90}, {2489, 90}, {2093, 90}, {1760, 90}, {1245, 110},
                            {880, 130}, {587, 160}, {370, 200}, {208, 400}};
constexpr Note Sinks[] = {{880, 200}, {740, 200}, {622, 220}, {523, 240}, {370, 300}, {262, 500}};
constexpr Note Sunrise[] = {{784, 180}, {1047, 180}, {1319, 180}, {1568, 260}, {1319, 130}, {2093, 600}};

// Up to ten letters on a line.
constexpr const char *briefings[StoryNights + 1] = {
    "Three\npeople are\nout there.\nFind them.\nBring them\nhome.",
    "Rocks, and\nthe cold.\nThe bar is\nhow long\nthey can\nhold on.",
    "Something\nswims when\nyou look\naway. Turn\nand stare\nit down.",
    "You cannot\nsee far.\nSound the\nhorn. They\nwill call\nback.",
    "Not every\nlight is a\nperson.\nReal ones\nwave.",
    "Waves.\nPoint the\nbow right\nat them or\nthey come\naboard.",
    "Arms, all\nasleep.\nOars and\nhorn wake\nthem. Row,\nthen glide",
    "Something\nput out\nthe light.\nStare. Eye\nwide open?\nHORN!",
    "No dawn.\nEach one\nyou save\nbuys the\nothers\ntime.",
};

bool passed(int night) { return stars[night] > 0; }
bool unlocked(int night) {
  return night == Endless ? passed(EndlessAfter - 1) : night == 0 || passed(night - 1);
}

const char *keyFor(int night) {
  static char key[] = "lh0";
  key[2] = '0' + night;
  return key;
}

int peopleSaved() {
  int n = 0;
  for (uint8_t mask : met)
    for (; mask; mask &= mask - 1)
      ++n;
  return n;
}

void open() {
  flow.rotates = false;
  flow.open();
  best = flow.records.getUInt(BestKey);
  chosen = 0;
  for (int i = 0; i < StoryNights; ++i) {
    const uint32_t saved = flow.records.getUInt(keyFor(i));
    stars[i] = saved & 3;
    met[i] = saved >> 8;
  }
  while (chosen < Endless && passed(chosen))
    ++chosen;
  card = 0;
}

void stopListening() {
  if (listening)
    Microphone::end();
  listening = false;
}

void close() {
  stopListening();
  flow.close();
}

void pause() { flow.pause(); }
bool keepAwake() { return flow.screen == TiltGame::Playing && !card; }

void begin() {
  game.start(chosen, esp_random());
  card = chosen == 0 && !passed(0) ? 2 : 1;
  cardMs = 0;
  rowed = looked = blown = passed(0);
  swept = 0;
  bothRightMs = loudMs = 0;
  beatAt = 0;
}

void finish(uint32_t now) {
  flow.finish(now, 900);
  record = false;
  if (chosen == Endless) {
    record = game.saved > static_cast<int>(best);
    if (record)
      flow.records.putUInt(BestKey, best = game.saved);
    if (record)
      Sound::play(Sound::Record, Sound::Important);
    return;
  }
  const uint8_t earned = max<int>(stars[chosen], game.stars());
  const uint8_t people = met[chosen] | (game.passed() ? game.savedMask() : 0);
  if (earned != stars[chosen] || people != met[chosen]) {
    stars[chosen] = earned;
    met[chosen] = people;
    flow.records.putUInt(keyFor(chosen), earned | people << 8);
  }
}

// Blowing or shouting into the microphone, or both right buttons together,
// which would otherwise pull one oar in both directions.
bool hornSounded(const Buttons &buttons, uint32_t ms) {
  int16_t samples[160];
  int count;
  // The microphone hears the buzzer, so skip that part of a blast and go on after.
  const bool deaf = Sound::audible();
  while (listening && (count = Microphone::read(samples, 160)) > 0) {
    // A noise that goes on is learned as background. A blast is not.
    if (!deaf)
      loudness.add(samples, count, loudMs > 0 && loudMs < 700);
  }
  if (!deaf)
    loudMs = loudness.loud() ? loudMs + ms : 0; // clicks from the buttons are shorter
  const bool both = buttons[ButtonId::RightUp].held && buttons[ButtonId::RightDown].held;
  bothRightMs = both ? bothRightMs + ms : 0;
  return bothRightMs > 110 || (!deaf && loudMs > 140 && loudMs < 700);
}

void spoken(Say say) {
  using Sound::play;
  using Sound::Important;
  switch (say) {
    case Say::Aboard: return play(Boarding);
    case Say::BoatFull:
    case Say::EdgeOfSea: return play(Refuse);
    case Say::Home: return play(Safe, Important);
    case Say::Snatched:
    case Say::Bitten: return play(Bite, Important);
    case Say::Crash: return play(Crash, Important);
    case Say::Drenched: return play(Swamped, Important);
    case Say::Struck: return play(Warning, Important);
    case Say::Tiring: return play(Hurry);
    case Say::Lost: return play(Lost);
    case Say::Mended: return play(Repair);
    case Say::WaveComes: return play(Swell, Important);
    case Say::Exposed:
    case Say::EyeHurts: return play(Shriek, Important);
    case Say::EyeOpens: return play(EyeOpens, Important);
    case Say::EyeDies: return play(EyeDies, Important);
    default: return;
  }
}

// The game as it was before a step, to notice what the step changed.
struct Moment {
  Game::Phase phase;
  Say said;
  float saidFor, horn, jolt, oars[2], answering[MaxSouls];
  bool lightning;
};

Moment moment() {
  Moment m = {};
  m.phase = game.phase;
  m.said = game.said;
  m.saidFor = game.saidFor;
  m.horn = game.horn;
  m.jolt = game.jolt;
  m.lightning = game.lightning;
  for (int i = 0; i < 2; ++i)
    m.oars[i] = game.oars[i].phase;
  for (int i = 0; i < MaxSouls; ++i)
    m.answering[i] = game.souls[i].answering;
  return m;
}

void sounds(const Moment &last, uint32_t now) {
  if (game.phase != last.phase) {
    if (game.phase == Game::Sinking)
      Sound::play(Sinks, Sound::Important);
    else if (game.phase == Game::Dawn)
      Sound::play(Sunrise, Sound::Important);
    else if (last.phase == Game::Rowing)
      Sound::play(Sound::GameOver, Sound::Important);
    return;
  }
  if (game.phase != Game::Rowing)
    return;

  if (game.said != last.said || game.saidFor < last.saidFor)
    spoken(game.said);
  else if (game.jolt > last.jolt + 0.05f)
    Sound::play(Thud);
  if (game.lightning && !last.lightning)
    Sound::play(Thunder);
  if (game.horn > last.horn)
    Sound::play(Horn);
  // Everyone answers the horn in a voice of their own. False lights never do.
  for (int i = 0; i < MaxSouls; ++i) {
    if (game.souls[i].answering > last.answering[i])
      Sound::tone(1400 + game.souls[i].who * 173 % 900, 110);
  }

  // The heart beats faster as something the crew has noticed comes closer.
  if (const Lurker *near = game.threat()) {
    if (now - beatAt >= 300 + 45 * distance(near->at, game.boat)) {
      beatAt = now;
      Sound::play(Heartbeat, Sound::Quiet);
    }
  }
  for (int i = 0; i < 2; ++i) { // a well timed stroke knocks higher
    const Oar &oar = game.oars[i];
    if (oar.phase > 0 && (last.oars[i] == 0 || oar.phase < last.oars[i]))
      Sound::tone(oar.power > 1 ? 392 : 262, 12, Sound::Quiet);
  }
}

void update(const Buttons &buttons, uint32_t now) {
  const TiltGame::Screen before = flow.screen;
  const bool cleared = chosen != Endless && game.passed();
  const TiltGame::Event event = flow.update(buttons, now);
  if (event == TiltGame::Option) {
    do
      chosen = (chosen + 1) % (Endless + 1);
    while (!unlocked(chosen));
  }
  if (before == TiltGame::Result && flow.screen != before && cleared)
    ++chosen; // on to the next night, now or from the title
  if (event == TiltGame::Start)
    begin();
  if (flow.screen == TiltGame::Paused && buttons[ButtonId::LeftDown].pressed)
    game.look = 0; // the view is centered along with the board
  if (flow.screen != TiltGame::Playing)
    return stopListening();
  if (before != TiltGame::Playing) {
    loudness = {};
    listening = Microphone::begin();
    return; // the button that started or resumed play is not a stroke
  }

  if (card) {
    cardMs += flow.elapsedMs;
    if (cardMs > 350 && buttons[ButtonId::RightDown].pressed) {
      --card;
      cardMs = 0;
      Sound::play(Sound::Select);
    }
    return;
  }

  Input in = {};
  for (int i = 0; i < 4; ++i) {
    const ButtonInput &button = buttons[static_cast<ButtonId>(i)];
    in.held[i] = button.held;
    in.pressed[i] = button.pressed;
  }
  in.turn = flow.filter.turn(flow.rates);
  in.horn = hornSounded(buttons, flow.elapsedMs);
  const Moment last = moment();
  game.step(in, flow.elapsedMs);
  sounds(last, now);

  rowed |= length(game.boat) > 16;
  swept += fabsf(in.turn) * flow.elapsedMs * 0.001f;
  looked |= rowed && swept > 90;
  blown |= game.horn > 0;
  if (game.phase == Game::Over)
    finish(now);
}

// ---- Pictures ----

// Centered text on black, one line for each '\n' or whenever ten letters are full.
int paragraph(Adafruit_SSD1306 &d, int y, const char *text, int spacing = 9) {
  while (*text) {
    int length = 0, fits = 0;
    for (; text[length] && text[length] != '\n' && length <= 10; ++length)
      if (text[length] == ' ')
        fits = length;
    if (length <= 10)
      fits = length;
    char part[11];
    snprintf(part, sizeof(part), "%.*s", fits, text);
    d.fillRect(32 - fits * 3 - 2, y - 1, fits * 6 + 3, 9, Black);
    Ui::centered(d, y, part);
    y += spacing;
    text += fits;
    if (*text)
      ++text; // the space or line break
  }
  return y;
}

void tag(Adafruit_SSD1306 &d, int y, const char *text) { // black on white
  const int width = strlen(text) * 6 + 3;
  d.fillRect(32 - width / 2 - 1, y - 2, width + 1, 11, White);
  d.setTextColor(Black);
  Ui::centered(d, y, text);
  d.setTextColor(White);
}

void star(Adafruit_SSD1306 &d, int x, int y, bool full) {
  static constexpr char Full[] = "....#........#.......###...#########.#######...#####....##.##...##...##..#.....#.";
  static constexpr char Empty[] = "....#........#.......#.#...####.####.#.....#...#...#....#.#.#...##...##..#.....#.";
  Ui::sprite(d, x, y, 9, full ? Full : Empty);
}
void starRow(Adafruit_SSD1306 &d, int y, int count) {
  for (int i = 0; i < 3; ++i)
    star(d, 14 + i * 13, y, i < count);
}

struct Line { const char *heading, *text; };
Line lineFor(Say say) {
  switch (say) {
    case Say::Aboard: return {people[game.about].name, people[game.about].words};
    case Say::BoatFull: return {"BOAT FULL", "Row home first"};
    case Say::Home: return {people[game.about].name, "is safe"};
    case Say::Snatched: return {"IT TOOK", people[game.about].name};
    case Say::Bitten: return {"BITTEN!", nullptr};
    case Say::Crash: return {"ROCKS!", nullptr};
    case Say::Drenched: return {"SWAMPED!", nullptr};
    case Say::Struck: return {"LOOK OUT!", "Stay off the foam"};
    case Say::Tiring: return {"HURRY!", "They are so cold"};
    case Say::Lost: return {"WE LOST", people[game.about].name};
    case Say::Mended: return {"PLANKS!", "Hull mended"};
    case Say::HullFine: return {"PLANKS", "Hull is fine"};
    case Say::WaveComes: return {"BIG WAVE!", "Turn bow to it"};
    case Say::EdgeOfSea: return {"OPEN SEA", "Turn back"};
    case Say::Exposed: return {"NOT HUMAN!", nullptr};
    case Say::EyeOpens: return {"IT WAKES", "Stare at it!"};
    case Say::EyeHurts: return {"IT HURTS!", game.eye.wounds == Eye::Wounds - 1 ? "Once more" : "Again!"};
    case Say::EyeDies: return {"IT SINKS", nullptr};
    default: return {nullptr, nullptr};
  }
}

// Marks on a strip that covers a quarter turn to each side of the view.
int onCompass(float angle, bool &outside) {
  const float off = wrap(angle - game.viewAngle()) / (Pi / 2);
  outside = fabsf(off) > 1;
  return 32 + lroundf(29 * fmaxf(-1, fminf(1, off)));
}

void drawCompass(Adafruit_SSD1306 &d) {
  constexpr int Y = 9;
  d.fillRect(0, Y - 1, 64, 8, Black);
  for (int i = 0; i < 16; ++i) { // ticks slide past as the view turns
    bool outside;
    const int x = onCompass(i * Pi / 8, outside);
    if (!outside)
      d.drawPixel(x, Y + 6, White);
  }
  bool astern; // where the bow points
  const int bow = onCompass(game.heading, astern);
  if (!astern)
    d.fillTriangle(bow - 2, Y + 8, bow + 2, Y + 8, bow, Y + 6, White);
  auto mark = [&](Vec place, const char *art) {
    bool outside;
    const int x = onCompass(bearing(place - game.boat), outside);
    if (outside) { // an arrow toward the shorter way round
      const int dir = x > 32 ? 1 : -1, tip = x > 32 ? 63 : 0;
      d.fillTriangle(tip, Y + 2, tip - 3 * dir, Y - 1, tip - 3 * dir, Y + 5, White);
      Ui::sprite(d, x > 32 ? 54 : 5, Y, 5, art);
    } else {
      Ui::sprite(d, x - 2, Y, 5, art);
    }
  };
  static constexpr char House[] = "..#...###.#####.#.#..###.";
  static constexpr char Person[] = ".###..###...#..#####..#..";
  static constexpr char Wall[] = "..##..#..##...#...#######";
  for (const Soul &s : game.souls)
    if (s.state == Soul::Waiting && s.known > 0 && (s.known > 6 || millis() / 200 % 2))
      mark(s.at, Person);
  for (const FalseLight &f : game.falseLights) // looks just like a person
    if (f.state == FalseLight::Luring && f.known > 0 && (f.known > 6 || millis() / 200 % 2))
      mark(f.at, Person);
  mark({0, 0}, House);
  if (game.wave.on && game.wave.ahead > 0 && millis() / 120 % 2)
    mark(game.boat + toward(game.wave.from) * 10, Wall);
}

void drawStatus(Adafruit_SSD1306 &d) {
  d.fillRect(0, 0, 64, 8, Black);
  static constexpr char Heart[] = ".#.#.##########.###...#..";
  static constexpr char Gone[] = ".#.#.#.#.##...#.#.#...#..";
  for (int i = 0; i < MaxHull; ++i)
    if (i < game.hull || game.shield <= 0 || millis() / 100 % 2)
      Ui::sprite(d, i * 6, 1, 5, i < game.hull ? Heart : Gone);
  char text[8];
  if (game.night == Endless)
    snprintf(text, sizeof(text), "%d", game.saved);
  else
    snprintf(text, sizeof(text), "%d/%d", game.saved, game.plan.souls);
  Ui::tiny(d, game.night == Endless ? 28 : 24, 1, text);
  // How long the people in the water can hold on, or how much the Eye can take.
  const bool fight = game.eye.state != Eye::None && game.eye.state != Eye::Gone;
  if (!game.plan.hold && !fight)
    return;
  const float left = fight ? 1 - float(game.eye.wounds) / Eye::Wounds : game.hold / game.plan.hold;
  if (fight || left > 0.3f || millis() / 160 % 2) {
    d.drawRect(41, 1, 23, 5, White);
    d.fillRect(42, 2, lroundf(21 * left), 3, White);
  }
}

// Corners that close in on whatever is being stared at.
void drawStare(Adafruit_SSD1306 &d) {
  auto close = [&](Vec at, float height, float size, float done) {
    int x, y;
    if (!onScreen(at, height, x, y))
      return;
    const int r = min(26.0f, max(6.0f, size * 50 / max(1.0f, distance(at, game.boat)))) + lroundf(7 * (1 - done));
    for (int i = 0; i < 4; ++i) {
      const int sx = i % 2 ? 1 : -1, sy = i / 2 ? 1 : -1;
      for (int thick = 0; thick < 2; ++thick) { // black behind white
        const int cx = x + sx * (r - thick), cy = y + sy * (r - thick), color = thick ? White : Black;
        d.drawLine(cx, cy, cx - sx * 4, cy, color);
        d.drawLine(cx, cy, cx, cy - sy * 4, color);
      }
    }
  };
  for (const Lurker &l : game.lurkers)
    if (l.state == Lurker::Stalking && l.watched)
      close(l.at, 0.8f, 1.8f, l.fear);
  for (const FalseLight &f : game.falseLights)
    if (f.state == FalseLight::Luring && f.watched)
      close(f.at, 0.8f, 1.6f, f.doubt / 2.4f);
  if (game.eye.state == Eye::Open && game.eye.watched && !game.eye.ready())
    close(game.eye.at, 4.3f, 6, game.eye.wide);
}

// Something is coming, and it is not in view.
void drawWarning(Adafruit_SSD1306 &d) {
  const Lurker *threat = game.threat();
  if (!threat)
    return;
  const float side = wrap(bearing(threat->at - game.boat) - game.viewAngle());
  if (fabsf(side) < 0.5f || millis() / 110 % 3 == 0)
    return;
  const int x = side > 0 ? 58 : 5, dir = side > 0 ? 1 : -1;
  d.fillRect(x - 5, 57, 11, 19, Black);
  d.fillTriangle(x + 5 * dir, 66, x - dir, 60, x - dir, 72, White);
  d.fillRect(x - 4 * dir - (dir < 0), 61, 2, 7, White);
  d.fillRect(x - 4 * dir - (dir < 0), 70, 2, 2, White);
  if (game.aboard()) { // a lookout tells you more
    const bool behind = fabsf(side) > 2.1f;
    tag(d, 74, behind ? "BEHIND US!" : side > 0 ? "RIGHT!" : "LEFT!");
  }
}

void drawVoices(Adafruit_SSD1306 &d) {
  for (const Soul &s : game.souls) {
    const bool near = distance(s.at, game.boat) < 14 && game.ageMs / 700 % 3 == 0;
    if (s.state != Soul::Waiting || (s.answering <= 0 && !near))
      continue;
    int x, y;
    const bool ahead = onScreen(s.at, 2.4f, x, y);
    if (!s.answering && (!ahead || x < 4 || x > 60))
      continue;
    if (!ahead) {
      x = wrap(bearing(s.at - game.boat) - game.viewAngle()) > 0 ? 64 : 0;
      y = 40;
    }
    const char *text = s.who == 2 ? "WOOF!" : s.who == 14 ? "MEOW!" : s.answering > 0 ? "HERE!" : "HEY!";
    const int width = strlen(text) * 6;
    x = max(0, min(64 - width, x - width / 2));
    y = max(26, min(60, y - 9 - int(s.answering * 6) % 2));
    d.fillRect(x - 1, y - 1, width + 1, 9, Black);
    d.setCursor(x, y);
    d.print(text);
  }
}

// Things worth pointing out before it is too late.
void drawAdvice(Adafruit_SSD1306 &d) {
  if (game.eye.ready() && millis() / 120 % 3)
    return tag(d, 74, "HORN!");
  if (game.stirring() > 0.4f && millis() / 150 % 4)
    return tag(d, 88, "SHHH!");
  // Passengers notice when somebody out there is not waving.
  for (const FalseLight &f : game.falseLights)
    if (f.state == FalseLight::Luring && f.watched && f.doubt > 0.8f && game.aboard())
      return tag(d, 88, "Not waving");
}

void drawMessage(Adafruit_SSD1306 &d) {
  const float shown = game.said == Say::Aboard ? 3 : 2.2f;
  if (game.saidFor > shown)
    return;
  const Line line = lineFor(game.said);
  if (!line.heading)
    return;
  // Over the sky, or over the boat when there is something up there to look at.
  const int y = (game.eye.state != Eye::None ? 92 : 20) - (game.saidFor < 0.08f ? 4 : 0);
  tag(d, y, line.heading);
  if (line.text)
    paragraph(d, y + 12, line.text);
}

void drawLesson(Adafruit_SSD1306 &d) {
  if (blown || game.phase != Game::Rowing)
    return;
  d.fillRect(0, 98, 64, 29, Black);
  d.drawRoundRect(0, 98, 64, 29, 3, White);
  if (!rowed) {
    Ui::pad(d, 9, 102, Ui::only(ButtonId::LeftUp) | Ui::only(ButtonId::RightUp));
    d.setCursor(23, 103);
    d.print("Hold");
    Ui::centered(d, 115, "to row");
  } else if (!looked) {
    Ui::centered(d, 103, "Turn board");
    Ui::centered(d, 115, "to look");
  } else {
    Ui::pad(d, 9, 102, Ui::only(ButtonId::RightUp) | Ui::only(ButtonId::RightDown));
    d.setCursor(23, 103);
    d.print("Horn");
    Ui::centered(d, 115, listening ? "or blow" : "to call");
  }
}

// Teeth from above and below, meeting in front of your face.
void drawJaws(Adafruit_SSD1306 &d) {
  const float t = game.jaws;
  if (t <= 0)
    return;
  const float shut = t > 0.65f ? fmaxf(0, 1 - (t - 0.65f) * 5) : fminf(1, t * 2.6f);
  const int reach = lroundf(72 * shut);
  for (int side = 0; side < 2; ++side) {
    const int gum = side ? 128 - reach + 26 : reach - 26, dir = side ? -1 : 1;
    if (side)
      d.fillRect(0, gum, 64, 128, Black);
    else if (gum > 0)
      d.fillRect(0, 0, 64, gum, Black);
    for (int i = -side; i < 5; ++i) {
      const int x = i * 14 + side * 7;
      d.fillTriangle(x - 1, gum, x + 14, gum, x + 6, gum + dir * 27, Black);
      d.fillTriangle(x + 1, gum, x + 12, gum, x + 6, gum + dir * 24, White);
      d.drawLine(x + 9, gum, x + 7, gum + dir * 15, Black);
    }
  }
}

void drawPlay(Adafruit_SSD1306 &d) {
  drawNight(d.getBuffer(), game);
  if (game.phase == Game::Sinking)
    return;
  if (game.phase == Game::Dawn) {
    if (game.night == LastNight) {
      if (game.phaseMs < 2400)
        paragraph(d, 22, "The light\nis lit.");
      else if (game.phaseMs > 7000)
        paragraph(d, 6, "Morning.");
    } else if (game.phaseMs > 900) {
      tag(d, 5, "DAWN");
    }
    return;
  }
  if (game.horn > 0) { // sound spreading from the bow
    const int radius = 6 + (0.9f - game.horn) * 70;
    for (int i = 0; i < 3; ++i)
      d.drawCircleHelper(32, 80, radius - i * 6 > 0 ? radius - i * 6 : 0, 3, White);
    tag(d, 88, "TOOOT!");
  }
  drawStare(d);
  drawVoices(d);
  drawAdvice(d);
  drawWarning(d);
  drawStatus(d);
  drawCompass(d);
  drawMessage(d);
  if (game.night == 0)
    drawLesson(d);
  if (game.resting > 0.5f) {
    tag(d, 84, "REST HERE");
    d.fillRect(8, 95, 48 * game.resting / 4, 4, White);
  }
  if (game.shield > 2.1f && game.jaws <= 0)
    d.fillRect(0, 0, 64, 128, SSD1306_INVERSE);
  drawJaws(d);
}

void drawCard(Adafruit_SSD1306 &d) {
  if (card == 2) {
    Ui::title(d, "YOUR OARS");
    Ui::buttonMap(d, 18, "Fwd", "Fwd", "Back", "Back");
    Ui::centered(d, 58, "Turn board");
    Ui::centered(d, 68, "= look");
    Ui::pad(d, 4, 83, Ui::only(ButtonId::RightUp) | Ui::only(ButtonId::RightDown));
    d.setCursor(17, 84);
    d.print("or blow");
    Ui::centered(d, 94, "= horn");
    Ui::prompt(d, "NEXT");
    return;
  }
  char heading[12];
  if (game.night == Endless)
    snprintf(heading, sizeof(heading), "ENDLESS");
  else
    snprintf(heading, sizeof(heading), "NIGHT %d", game.night + 1);
  Ui::centered(d, 2, heading);
  tag(d, 16, game.plan.name);
  // Written a letter at a time, as if into a log.
  char text[80];
  snprintf(text, min<size_t>(sizeof(text), cardMs / 22 + 1), "%s", briefings[game.night]);
  paragraph(d, 34, text, 10);
  Ui::prompt(d, "ROW OUT");
}

void drawResult(Adafruit_SSD1306 &d) {
  char text[16];
  if (game.night == Endless) {
    Ui::title(d, record ? "NEW BEST!" : "THE END");
    Ui::centered(d, 24, "SAVED");
    Ui::centered(d, 36, uint32_t(game.saved), 4);
    Ui::best(d, 80, best);
    Ui::hint(d, 97, ButtonId::RightUp, "Title");
    Ui::prompt(d, "RETRY");
    return;
  }
  const bool won = game.passed();
  if (won && game.night == LastNight) {
    Ui::title(d, "THE END");
    paragraph(d, 18, "You are\nthe Keeper\nnow.");
    starRow(d, 50, game.stars());
  } else {
    Ui::title(d, won ? game.stars() == 3 ? "PERFECT!" : "DAWN"
                 : game.hull ? "TOO FEW" : "YOU SANK");
    starRow(d, 20, won ? game.stars() : 0);
    snprintf(text, sizeof(text), "Home %d/%d", game.saved, game.plan.souls);
    Ui::centered(d, 36, text);
    if (won) { // what the next star takes
      Ui::centered(d, 48, game.stars() == 1 ? "Save all" : game.stars() == 2 ? "No damage" : "Well rowed");
    } else {
      snprintf(text, sizeof(text), "Need %d", game.needed());
      Ui::centered(d, 48, text);
    }
  }
  Ui::centered(d, 66, "RESCUED");
  snprintf(text, sizeof(text), "%d of %d", peopleSaved(), PeopleCount);
  Ui::centered(d, 77, text);
  Ui::hint(d, 97, ButtonId::RightUp, "Title");
  Ui::prompt(d, won ? "NEXT" : "RETRY");
}

void drawTitleScreen(Adafruit_SSD1306 &d) {
  drawTitle(d.getBuffer(), millis(), 60);
  Ui::centered(d, 62, "LIGHTHOUSE");
  char text[12];
  if (chosen == Endless)
    snprintf(text, sizeof(text), "Endless");
  else
    snprintf(text, sizeof(text), "Night %d", chosen + 1);
  if (flow.drawWaiting(d, 78)) {
    Ui::menuHint(d, 103);
    return;
  }
  if (unlocked(1))
    Ui::hint(d, 74, ButtonId::RightUp, text);
  else
    Ui::centered(d, 74, text);
  Ui::centered(d, 84, plans[chosen].name);
  if (chosen == Endless)
    Ui::best(d, 94, best);
  else if (passed(chosen))
    starRow(d, 93, stars[chosen]);
  else
    Ui::menuHint(d, 97);
  Ui::prompt(d, "START");
}

void draw(Adafruit_SSD1306 &d) {
  if (flow.screen == TiltGame::Title)
    return drawTitleScreen(d);
  if (flow.screen == TiltGame::Result)
    return drawResult(d);
  if (card)
    drawCard(d);
  else
    drawPlay(d);
  if (flow.screen == TiltGame::Paused) {
    Ui::paused(d);
    d.fillRect(0, 87, 64, 41, Black);
    if (!flow.drawWaiting(d, 96))
      Ui::hint(d, 100, ButtonId::LeftDown, "Recenter");
  }
}
}

extern const App lighthouseApp = {"Lighthouse", Icons::Lighthouse, open, update, draw,
                                  close, pause, nullptr, keepAwake};
