#include "Panic.h"
#include "App.h"
#include "Icons.h"
#include "MicAudio.h"
#include "Microphone.h"
#include "Sound.h"
#include "TiltGame.h"
#include "Ui.h"

namespace {
using namespace Panic;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr char BestKey[] = "panic";

TiltGame game;
Session session;
MicAudio::LoudnessMeter loudness;
bool listening, record;
uint32_t best;

using Sound::Note;
constexpr Note Announce[] = {{1568, 45}, {0, 25}, {1568, 45}, {0, 25}, {2349, 90}};
constexpr Note Hit[] = {{2093, 25}, {2794, 35}};
constexpr Note Win[] = {{1568, 60}, {2093, 60}, {2637, 130}};
constexpr Note Lose[] = {{494, 110}, {0, 30}, {370, 110}, {0, 30}, {277, 220}};
constexpr Note Faster[] = {{1568, 50}, {1760, 50}, {1976, 50}, {2217, 50},
                           {2489, 50}, {2794, 50}, {3136, 160}};
constexpr Note ExtraLife[] = {{1319, 70}, {1568, 70}, {2637, 70}, {2093, 70}, {2349, 70}, {3136, 160}};
constexpr uint16_t cornerNotes[] = {1047, 1568, 2093, 2637}; // for COPY!

// What the last update looked like, to notice what is new.
struct Moment { int phase, count, corner, target, tick; };
Moment heard;

struct Command { const char *word, *hint; };
constexpr Command commands[KindCount] = {
    {"CATCH", "Tilt"},       {"DODGE", "Tilt"},       {"WHACK", "Its button"},
    {"FIND!", "Odd one"}, {"COPY!", "Watch 1st"}, {"PUMP!", "Left+right"},
    {"STOP!", "At arrows"}, {"SHAKE", "Like mad"}, {"STILL", "Don't move"},
    {"BLOW!", "Into mic"},   {"FLIP!", "Over+back"}, {"TURN!", "Like a key"},
};

const Command &command(const Round &round) { return commands[static_cast<int>(round.kind)]; }

void open() {
  game.open();
  best = game.records.getUInt(BestKey);
}

void stopListening() {
  Microphone::end();
  listening = false;
}

void close() {
  stopListening();
  game.close();
}

void pause() { game.pause(); }
bool keepAwake() { return game.screen == TiltGame::Playing; }

Input readInput(const Buttons &buttons) {
  Input in = {};
  for (int i = 0; i < 4; ++i)
    in.pressed[i] = buttons[static_cast<ButtonId>(i)].pressed;
  in.tilt = game.tilt.x;
  in.facing = game.filter.facing();
  in.spin = game.filter.spin(game.rates);
  in.jolt = game.filter.jolt(game.rates, game.acceleration);

  const bool blowing = session.phase == Session::Playing && session.round.kind == Kind::Blow;
  int16_t samples[160];
  int count;
  const bool deaf = Sound::audible(); // it would hear the buzzer
  while ((count = Microphone::read(samples, 160)) > 0) {
    if (!deaf)
      loudness.add(samples, count, blowing);
  }
  in.loud = !deaf && loudness.loud();
  return in;
}

void outcomeSound() {
  if (session.round.result == Round::Lost)
    Sound::play(Lose, Sound::Important);
  else if (session.bonusLife)
    Sound::play(ExtraLife, Sound::Important);
  else if (session.faster)
    Sound::play(Faster, Sound::Important);
  else
    Sound::play(Win, Sound::Important);
}

void sounds() {
  const Round &round = session.round;
  const Moment last = heard;
  // The fuse ticks twice as fast in the second half.
  const float burnt = round.progress();
  heard = {session.phase, round.count, round.litCorner(), round.target,
           int(burnt < 0.5f ? burnt * 8 : burnt * 16 - 4)};
  if (heard.phase != last.phase) {
    if (session.phase == Session::Ready)
      Sound::play(Announce, Sound::Important);
    else if (session.phase == Session::Outcome)
      outcomeSound();
    return;
  }
  // Blowing is measured with the microphone, so nothing may sound meanwhile.
  if (session.phase != Session::Playing || round.kind == Kind::Blow)
    return;
  if (round.kind == Kind::Copy) { // each corner has a note, and no ticks interfere
    if (heard.count != last.count)
      Sound::tone(cornerNotes[round.sequence[round.count - 1]], 120);
    else if (heard.corner >= 0 && heard.corner != last.corner)
      Sound::tone(cornerNotes[heard.corner], 180);
  } else if (heard.count != last.count) {
    Sound::play(Hit);
  } else if (round.kind == Kind::Flip && heard.target != last.target) {
    Sound::play(Sound::Ready); // face down, where the screen cannot be seen
  } else if (heard.tick != last.tick) {
    Sound::tone(burnt < 0.5f ? 880 : 1175, 8, Sound::Quiet);
  }
}

void update(const Buttons &buttons, uint32_t now) {
  const bool wasPlaying = game.screen == TiltGame::Playing;
  const TiltGame::Event event = game.update(buttons, now);
  if (game.screen != TiltGame::Playing) {
    if (listening)
      stopListening();
    return;
  }
  if (!wasPlaying) {
    loudness = {};
    listening = Microphone::begin();
  }
  if (event == TiltGame::Start) { // without a microphone, leave out its game
    session.start(esp_random(), listening ? AllKinds : AllKinds & ~maskOf(Kind::Blow));
    heard = {};
    heard.phase = -1;
  }
  // The button that started or resumed play is not a move.
  session.step(wasPlaying ? readInput(buttons) : Input{}, game.elapsedMs);
  sounds();

  if (session.phase == Session::Over) {
    game.finish(now);
    record = session.score > static_cast<int>(best);
    if (record) {
      best = session.score;
      game.records.putUInt(BestKey, best);
    }
    Sound::result(record);
  }
}

// ---- Pictures ----

constexpr char Basket[] =
    "#################"
    "#.#.#.#.#.#.#.#.#"
    "##.#.#.#.#.#.#.##"
    ".#.#.#.#.#.#.#.#."
    ".##.#.#.#.#.#.##."
    "..#############..";
constexpr char Runner[] =
    "...###..."
    "...###..."
    "...###..."
    ".#######."
    "#..###..#"
    "#..###..#"
    "...###..."
    "..##.##.."
    ".##...##."
    ".#.....#.";
constexpr char Mole[] =
    "......########......"
    "....############...."
    "...##############..."
    "..####oo####oo####.."
    "..####oo####oo####.."
    "..################.."
    ".######oooooo######."
    ".#####o######o#####."
    ".#######o##o#######."
    ".#######oooo#######."
    ".##################."
    ".##################.";
constexpr char Bomb[] =
    "...........#...#...."
    "..........#..#.#...."
    ".........#....#..#.."
    ".........##........."
    "......########......"
    "....##oo########...."
    "...##oo##########..."
    "...#oo###########..."
    "...##############..."
    "...##############..."
    "....############...."
    "......########......";
constexpr char Bear[] =
    "...####..................####..."
    "..#....#................#....#.."
    ".#..##..################..##..#."
    ".#..#......................#..#."
    "..##........................##.."
    "..#..........................#.."
    ".#............................#."
    ".#............................#."
    ".#............................#."
    ".#............................#."
    ".#..........########..........#."
    ".#.........##########.........#."
    ".#..........########..........#."
    "..#............##............#.."
    "..#.........#..##..#.........#.."
    "...#.........##..##.........#..."
    "....##....................##...."
    "......####################......";
constexpr char Can[] =
    "..####..####.."
    ".############."
    "##############"
    "#............#"
    "#..########..#"
    "#.##oooooo##.#"
    "#.#oo####oo#.#"
    "#.#o##oo##o#.#"
    "#.#oo####oo#.#"
    "#.##oooooo##.#"
    "#..########..#"
    "#............#"
    "#.##########.#"
    "#............#"
    "#.##########.#"
    "#............#"
    "##############"
    ".############."
    "..##########..";

void corner(int id, int &x, int &y) {
  x = id < 2 ? 16 : 48;
  y = id % 2 ? 84 : 30;
}

// A black-on-white or white-on-black word that stands out over a picture.
void banner(Adafruit_SSD1306 &d, int y, const char *text) {
  d.fillRect(0, y - 2, 64, 21, Black);
  d.fillRect(0, y, 64, 17, White);
  d.setTextColor(Black);
  Ui::centered(d, y + 1, text, 2);
  d.setTextColor(White);
}

void heart(Adafruit_SSD1306 &d, int x, int y, bool full) {
  static constexpr char Full[] = ".##.##.#######.#####...###.....#...";
  static constexpr char Empty[] = ".##.##.#..#..#.#...#...#.#.....#...";
  Ui::sprite(d, x, y, 7, full ? Full : Empty);
}

void face(Adafruit_SSD1306 &d, int x, int y, bool odd, int level) {
  d.drawCircle(x, y, 13, White);
  d.fillCircle(x - 5, y - 3, 1, White);
  if (odd && level == 1) // winking
    d.drawFastHLine(x + 3, y - 3, 5, White);
  else
    d.fillCircle(x + 5, y - 3, 1, White);
  if (!(odd && level == 2)) { // no eyebrows
    d.drawFastHLine(x + 3, y - 7, 5, White);
    d.drawFastHLine(x - 7, y - 7, 5, White);
  }
  const int bend = odd && level == 0 ? -1 : 1;
  d.drawFastHLine(x - 3, y + 6 + bend, 7, White);
  d.drawPixel(x - 4, y + 6, White);
  d.drawPixel(x + 4, y + 6, White);
  d.drawPixel(x - 5, y + 6 - bend, White);
  d.drawPixel(x + 5, y + 6 - bend, White);
}

void drawPump(Adafruit_SSD1306 &d, const Round &r) {
  const int radius = 5 + 21 * r.count / r.goal, y = 72 - radius;
  if (r.result == Round::Won) {
    for (int i = 0; i < 12; ++i) {
      const float a = i * 0.5236f;
      d.drawLine(32 + 14 * cosf(a), 44 + 14 * sinf(a), 32 + 28 * cosf(a), 44 + 28 * sinf(a), White);
    }
  } else {
    d.fillCircle(32, y, radius, White);
    d.fillCircle(32 - radius / 2, y - radius / 2, radius / 6, Black);
    d.fillTriangle(32, 71, 29, 76, 35, 76, White);
    d.drawFastVLine(32, 76, 10, White);
  }
  for (int side = 0; side < 2; ++side) { // two pedals, the next one raised
    const bool next = r.target == side;
    const int x = side ? 35 : 3, top = next ? 88 : 97;
    if (next)
      d.fillRoundRect(x, top, 26, 9, 2, White);
    else
      d.drawRoundRect(x, top, 26, 9, 2, White);
    d.drawFastVLine(x + 13, top + 9, 106 - top, White);
  }
  d.drawFastHLine(0, 114, 64, White);
}

void drawStop(Adafruit_SSD1306 &d, const Round &r) {
  d.drawFastVLine(18, 0, 116, White);
  d.drawFastVLine(45, 0, 116, White);
  const int lift = lroundf(r.lift), door = r.target;
  for (int side : {4, 48}) { // the floor to stop at
    d.fillTriangle(side == 4 ? 6 : 57, door + 3, side == 4 ? 6 : 57, door + 13,
                   side == 4 ? 14 : 49, door + 8, White);
  }
  const int slack = r.tolerance();
  for (int x = 20; x < 45; x += 4) {
    d.drawFastHLine(x, door - slack, 2, White);
    d.drawFastHLine(x, door + 16 + slack, 2, White);
  }
  d.drawFastVLine(32, 0, lift, White);
  d.fillRect(21, lift, 22, 17, White);
  d.fillRect(23, lift + 2, 18, 13, Black);
  d.fillCircle(32, lift + 5, 2, White);
  d.fillRect(30, lift + 8, 5, 7, White);
}

void drawFlip(Adafruit_SSD1306 &d, const Round &r) {
  const bool over = r.target > 0;
  const int y = over ? 26 : 62;
  d.fillRoundRect(12, y, 34, 7, 3, White);
  if (r.count % 2 == 0 && !over)
    for (int x = 16; x < 44; x += 5)
      d.drawPixel(x, y + 2 + x % 3, Black);
  if (over)
    for (int x : {16, 29, 42})
      d.drawFastVLine(x, y + 12, 12, White);
  d.fillRect(6, 72, 46, 4, White);
  d.fillRect(8, 76, 42, 2, White);
  d.fillRect(52, 72, 12, 3, White);
  Ui::centered(d, 92, r.result == Round::Won ? "YUM!" : over ? "AND BACK!" : r.count ? "ONCE MORE!" : "TURN OVER!");
}

void drawTurn(Adafruit_SSD1306 &d, const Round &r) {
  constexpr int cx = 32, cy = 56;
  constexpr float rad = 0.01745f;
  d.drawRoundRect(1, 22, 62, 68, 4, White);
  d.drawCircle(cx, cy, 27, White);
  for (int a = -120; a <= 120; a += 15)
    d.drawPixel(cx + 24 * sinf(a * rad), cy - 24 * cosf(a * rad), White);
  for (float a = r.target - r.tolerance(); a <= r.target + r.tolerance(); a += 1.5f) {
    const float s = sinf(a * rad), c = cosf(a * rad);
    d.drawLine(cx + 20 * s, cy - 20 * c, cx + 26 * s, cy - 26 * c, White);
  }
  const float s = sinf(r.angle * rad), c = cosf(r.angle * rad);
  d.fillCircle(cx, cy, 8, White);
  d.drawLine(cx, cy, cx + 18 * s, cy - 18 * c, White);
  d.drawLine(cx + c, cy + s, cx + 18 * s, cy - 18 * c, White);
  d.drawLine(cx - c, cy - s, cx + 18 * s, cy - 18 * c, White);
  if (r.meter > 0)
    d.fillCircle(cx, cy, 5, Black);
  Ui::centered(d, 6, r.target > 0 ? "RIGHT >>" : "<< LEFT");
}

void drawRound(Adafruit_SSD1306 &d, const Round &r) {
  const uint32_t now = r.age;
  const bool won = r.result == Round::Won, lost = r.result == Round::Lost;
  int x, y;
  switch (r.kind) {
    case Kind::Catch:
      for (int i = 0; i < r.goal; ++i) {
        const Round::Thing &egg = r.things[i];
        if (egg.on)
          d.fillRoundRect(lroundf(egg.x) - 3, lroundf(egg.y) - 5, 7, 10, 3, White);
      }
      x = lroundf(r.player);
      if (won)
        d.fillRoundRect(x - 3, PlayerY - 5, 7, 10, 3, White);
      if (lost)
        d.fillRoundRect(lroundf(r.things[r.count].x) - 7, 112, 15, 3, 1, White);
      Ui::sprite(d, x - 8, PlayerY, 17, Basket);
      d.drawFastHLine(0, 115, 64, White);
      break;
    case Kind::Dodge:
      for (const Round::Thing &rock : r.things) {
        if (!rock.on)
          continue;
        x = lroundf(rock.x), y = lroundf(rock.y);
        d.fillCircle(x, y, 6, White);
        d.fillCircle(x - 2, y - 2, 1, Black);
        d.drawPixel(x + 3, y + 2, Black);
        d.drawFastVLine(x - 3, y - 14, 5, White);
        d.drawFastVLine(x + 3, y - 12, 4, White);
      }
      Ui::sprite(d, lroundf(r.player) - 4, PlayerY - 1, 9, Runner);
      d.drawFastHLine(0, 109, 64, White);
      break;
    case Kind::Whack:
      for (int i = 0; i < 4; ++i) {
        corner(i, x, y);
        d.drawRoundRect(x - 14, y + 9, 28, 9, 4, White);
        const int rise = now - r.lastHit < 60 ? 6 : 0;
        if (i == r.target && !won)
          Ui::sprite(d, x - 10, y - 3 + rise, 20, Mole);
        else if (i == r.decoy && !won)
          Ui::sprite(d, x - 10, y - 3 + rise, 20, Bomb);
        d.fillRect(x - 12, y + 12, 24, 4, Black);
      }
      d.drawFastHLine(0, 58, 64, White);
      for (int i = 0; i < r.goal; ++i)
        d.fillRect(32 - 3 * r.goal + i * 6, 56, 4, i < r.count ? 5 : 2, White);
      break;
    case Kind::Find:
      for (int i = 0; i < 4; ++i) {
        corner(i, x, y);
        face(d, x, y, i == r.target, r.level);
        if (lost && i == r.target && millis() / 100 % 2)
          d.drawRect(x - 15, y - 15, 31, 31, White);
      }
      break;
    case Kind::Copy:
      for (int i = 0; i < 4; ++i) {
        corner(i, x, y);
        const bool echo = r.count && r.sequence[r.count - 1] == i && now - r.lastHit < 160;
        if (i == r.litCorner() || echo)
          d.fillRoundRect(x - 14, y - 20, 28, 42, 5, White);
        else
          d.drawRoundRect(x - 14, y - 20, 28, 42, 5, White);
      }
      d.fillRect(8, 52, 48, 11, Black);
      Ui::centered(d, 54, r.showing() ? "WATCH" : "NOW YOU");
      break;
    case Kind::Pump:
      drawPump(d, r);
      break;
    case Kind::Stop:
      drawStop(d, r);
      break;
    case Kind::Shake: {
      const int wobble = won ? 0 : lroundf(r.meter * 4 * sinf(now * 0.05f));
      Ui::sprite(d, 18 + wobble, 44, 14, Can, 2);
      const int drops = won ? 26 : r.meter * 9;
      for (int i = 0; i < drops; ++i) {
        const int up = (now / 12 + millis() / 12 * won + i * 17) % 40;
        d.fillCircle(32 + (i * 29 % 23 - 11) * up / 20, 42 - up, i % 3 ? 0 : 1, White);
      }
      d.drawRect(4, 92, 56, 9, White);
      d.fillRect(6, 94, 52 * fminf(1, r.meter), 5, White);
      break;
    }
    case Kind::Still: {
      Ui::sprite(d, 0, 40, 32, Bear, 2);
      if (lost) { // awake
        for (int side : {20, 43}) {
          d.fillCircle(side, 56, 4, White);
          d.fillCircle(side, 56, 1, Black);
        }
      } else {
        d.drawFastHLine(16, 57, 9, White);
        d.drawFastHLine(39, 57, 9, White);
        const int drift = now / 90 % 14;
        Ui::tiny(d, 44, 30 - drift / 2, "Z");
        d.setCursor(52, 20 - drift / 2);
        d.print('Z');
      }
      // Harder rounds try to provoke a mistake.
      static constexpr const char *taunts[] = {"PRESS!", "SHAKE!", "QUICK!"};
      if (r.level && !won && !lost && now > 900 && now / 220 % 2)
        Ui::centered(d, 90, taunts[now / 880 % 3]);
      break;
    }
    case Kind::Blow:
      d.fillRoundRect(5, 78, 54, 26, 3, White);
      for (int i = 0; i < 7; ++i)
        d.fillCircle(9 + i * 8, 84, 3, Black);
      d.drawFastHLine(0, 106, 64, White);
      for (int i = 0; i < r.goal; ++i) {
        x = 32 + (2 * i - r.goal + 1) * 5;
        d.fillRect(x - 1, 60, 3, 18, White);
        if (i >= r.count) {
          const int sway = lroundf(sinf(now * 0.012f + i));
          d.fillCircle(x + sway, 53, 2, White);
          d.drawFastVLine(x + sway, 47, 4, White);
        } else {
          d.drawPixel(x, 54 - now / 60 % 8, White);
          d.drawPixel(x + 1, 48 - now / 60 % 8, White);
        }
      }
      if (!won && now / 200 % 2)
        Ui::centered(d, 20, "FFFFFF!");
      break;
    case Kind::Flip:
      drawFlip(d, r);
      break;
    case Kind::Turn:
      drawTurn(d, r);
      break;
    default:
      break;
  }

  // A fuse along the bottom shows the time left.
  const int left = lroundf(60 * fmaxf(0, 1 - r.progress()));
  d.fillRect(0, 118, 64, 10, Black);
  d.drawFastHLine(0, 123, left, White);
  d.drawFastHLine(0, 122, left, White);
  if (r.result == Round::Running) {
    const int flick = millis() / 50 % 2;
    d.drawLine(left - 3, 119 + flick, left + 3, 126 - flick, White);
    d.drawLine(left - 3, 126 - flick, left + 3, 119 + flick, White);
    d.drawFastHLine(left - 3 - flick, 123, 7 + 2 * flick, White);
  }
}

void drawReady(Adafruit_SSD1306 &d) {
  for (int i = 0; i < Session::MaxLives; ++i)
    heart(d, 10 + i * 12, 3, i < session.lives);
  Ui::centered(d, 16, uint32_t(session.score), 3);
  if (session.bonusLife || session.faster) {
    if (millis() / 120 % 2)
      Ui::centered(d, 44, session.bonusLife ? "EXTRA LIFE" : "FASTER!");
  }
  // The word drops into place.
  const int drop = session.phaseMs < 120 ? (120 - session.phaseMs) / 6 : 0;
  banner(d, 62 - drop, command(session.round).word);
  Ui::centered(d, 90, command(session.round).hint);
  const int width = 64 * session.phaseMs / session.readyMs;
  d.fillRect(32 - width / 2, 122, width, 2, White);
}

void draw(Adafruit_SSD1306 &d) {
  if (game.screen == TiltGame::Playing) {
    if (session.phase == Session::Ready)
      return drawReady(d);
    drawRound(d, session.round);
    if (session.phase != Session::Playing && session.phaseMs > 180)
      banner(d, 50, session.round.result == Round::Won ? "NICE!" : "OUCH!");
  } else if (game.screen == TiltGame::Result) {
    Ui::title(d, record ? "NEW BEST!" : "GAME OVER");
    Ui::centered(d, 24, "SCORE");
    Ui::centered(d, 36, uint32_t(session.score), 4);
    Ui::best(d, 80, best);
    Ui::hint(d, 97, ButtonId::RightUp, "Title");
    Ui::prompt(d, "RETRY");
  } else {
    if (game.screen == TiltGame::Title) {
      Ui::sprite(d, 0, 2, 16, Icons::Panic);
      Ui::sprite(d, 48, 2, 16, Icons::Panic);
      Ui::centered(d, 7, "PANIC");
      Ui::centered(d, 24, "Do what it");
      Ui::centered(d, 34, "says. FAST");
      Ui::best(d, 48, best);
    }
    game.drawControls(d);
    Ui::centered(d, 91, "4 lives");
  }
}
}

extern const App panicApp = {"Panic", Icons::Panic, open, update, draw,
                             close, pause, nullptr, keepAwake};
