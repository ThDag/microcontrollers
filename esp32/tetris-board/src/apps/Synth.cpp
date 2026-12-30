#include "Synth.h"
#include "App.h"
#include "Icons.h"
#include "Settings.h"
#include "Sound.h"
#include "Speaker.h"
#include "Store.h"
#include "SynthView.h"
#include "TiltGame.h"
#include "Ui.h"

namespace {
using namespace Synth;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr uint32_t HoldMs = 350, DoneHoldMs = 500, ClearHoldMs = 900,
                    NoticeMs = 1100, TipMs = 4500;

// Up to 16 letters.
constexpr const char *tips[] = {"TILT PICKS NOTES", "TIP = BRIGHTER", "HOLD BOTH RIGHT",
                                "LET GO TO DROP", "SHAKE FOR A FILL", "HOLD BEAT TO REC",
                                "HOLD VIBE = EDIT"};
constexpr int TipCount = sizeof(tips) / sizeof(tips[0]);

TiltGame flow;
Engine engine;
View view;
int chosen;
int16_t waiting[Block]; // rendered, but not yet taken by the speaker
int waitingFrom, waitingCount;
bool speaking, handsOff, topTap, bottomTap;
uint32_t shakenAt, noticeAt, playedMs, lastDraw;
const char *notice;

// The beat editor
constexpr const char *rowNames[RowCount] = {"KICK", "SNARE", "HAT", "OPEN HAT", "HAT ROLL"};
constexpr const char *ownKeys[] = {"beatA", "beatB", "beatC"}; // two rows in each
int row, at, beatBefore;
bool letGo;    // wait for the button that opened it
bool copied;   // it began as a copy of another beat, and nothing has changed yet
bool drumTap, clearing;
uint32_t saved[3];

uint32_t packed(int i) {
  return engine.own[2 * i] | (2 * i + 1 < RowCount ? uint32_t(engine.own[2 * i + 1]) << 16 : 0);
}

void load() {
  for (int i = 0; i < 3; ++i) {
    saved[i] = Store::get(ownKeys[i]);
    engine.own[2 * i] = saved[i];
    if (2 * i + 1 < RowCount)
      engine.own[2 * i + 1] = saved[i] >> 16;
  }
}

void save() { // only what changed: writing takes time and wears the flash
  for (int i = 0; i < 3; ++i) {
    if (!copied && saved[i] != packed(i))
      Store::put(ownKeys[i], saved[i] = packed(i));
  }
}

void open() {
  flow.open();
  load();
}

void hush() {
  Speaker::end();
  speaking = false;
  save();
}

void announce(const char *text, uint32_t now) {
  notice = text;
  noticeAt = now;
}

void startEditing() {
  copied = !engine.hasOwn();
  if (copied) // something to change is easier than nothing
    memcpy(engine.own, engine.rows(), sizeof(engine.own));
  beatBefore = engine.beat;
  engine.beat = Own;
  engine.editing = letGo = true;
  engine.controls = {};
  row = at = 0;
}

void stopEditing(uint32_t now) {
  if (!engine.editing)
    return;
  engine.editing = false;
  if (copied) { // only looked at
    memset(engine.own, 0, sizeof(engine.own));
    engine.beat = beatBefore;
    copied = false;
  } else if (!engine.hasOwn()) {
    engine.beat = NoDrums;
  }
  save();
  handsOff = true;
  topTap = bottomTap = false;
  announce(engine.beatName(), now);
}

void close() {
  stopEditing(millis());
  hush();
  flow.close();
}

void pause() { flow.pause(); }
bool keepAwake() { return flow.screen == TiltGame::Playing; }

// Keeps the speaker's buffer full. Without a speaker the song goes on in silence.
void feed(uint32_t ms) {
  int silent = speaking ? 0 : ms * (Rate / 1000);
  while (true) {
    if (!waitingCount) {
      if (!speaking && silent <= 0)
        return;
      engine.render(waiting, Block);
      waitingFrom = 0;
      waitingCount = Block;
    }
    if (!speaking) {
      silent -= waitingCount;
      waitingCount = 0;
      continue;
    }
    const int taken = Speaker::write(waiting + waitingFrom, waitingCount);
    waitingFrom += taken;
    waitingCount -= taken;
    if (waitingCount)
      return;
  }
}

// Taps count when let go, because holding both left buttons leaves the app.
void leftButtons(const Buttons &buttons, uint32_t now) {
  const ButtonInput &top = buttons[ButtonId::LeftUp], &bottom = buttons[ButtonId::LeftDown];
  if (top.pressed)
    topTap = true;
  if (bottom.pressed)
    bottomTap = true;
  if (top.held && bottom.held) {
    topTap = bottomTap = false;
    engine.recording = false; // keeps the loop as it is
    return;
  }
  if (topTap && top.heldFor(now) >= HoldMs)
    engine.record(true);
  if (!top.held && topTap) {
    topTap = false;
    if (engine.recording) {
      engine.record(false);
    } else {
      engine.nextBeat();
      announce(engine.beatName(), now);
    }
  }
  if (bottomTap && bottom.heldFor(now) >= HoldMs)
    return startEditing();
  if (!bottom.held && bottomTap) {
    bottomTap = false;
    chosen = (engine.vibe + 1) % VibeCount;
    engine.setVibe(chosen);
    announce(vibes[chosen].name, now);
  }
}

void edit(const Buttons &buttons, uint32_t now) {
  if (letGo) {
    letGo = buttons.anyHeld();
    drumTap = clearing = false;
    return;
  }
  const ButtonInput &back = buttons[ButtonId::LeftUp], &next = buttons[ButtonId::LeftDown];
  if (back.action() && !next.held)
    at = (at + Bar - 1) % Bar;
  if (next.action() && !back.held)
    at = (at + 1) % Bar;

  const ButtonInput &hit = buttons[ButtonId::RightDown];
  if (hit.pressed) {
    copied = false;
    engine.own[row] ^= 1 << at;
    if (engine.own[row] >> at & 1)
      engine.hear(row);
    clearing = true;
  } else if (clearing && hit.heldFor(now) >= ClearHoldMs) {
    engine.own[row] = 0;
    announce("CLEARED", now);
    clearing = false;
  }

  const ButtonInput &drum = buttons[ButtonId::RightUp];
  if (drum.pressed)
    drumTap = true;
  if (drumTap && drum.heldFor(now) >= DoneHoldMs)
    return stopEditing(now);
  if (drumTap && !drum.held) {
    drumTap = false;
    row = (row + 1) % RowCount;
    engine.hear(row);
    notice = nullptr;
  }
}

void update(const Buttons &buttons, uint32_t now) {
  const TiltGame::Screen before = flow.screen;
  const TiltGame::Event event = flow.update(buttons, now);
  if (event == TiltGame::Option)
    chosen = (chosen + 1) % VibeCount;
  if (event == TiltGame::Start) {
    stopEditing(now);
    const bool own = engine.beat == Own;
    engine.start(chosen);
    if (own) // a new song, but still the player's beat
      engine.beat = Own;
    view.reset(engine);
    playedMs = 0;
    announce(vibes[chosen].name, now);
  }
  if (flow.screen != TiltGame::Playing)
    return hush();
  if (before != TiltGame::Playing) {
    waitingCount = 0;
    topTap = bottomTap = false;
    handsOff = letGo = true; // the button that started play is not a note
    speaking = Settings::sound() && Speaker::begin(Rate);
  }

  playedMs += flow.elapsedMs;
  if (engine.editing) {
    edit(buttons, now);
    return feed(flow.elapsedMs);
  }
  leftButtons(buttons, now);
  if (engine.editing)
    return feed(flow.elapsedMs);
  const bool lead = buttons[ButtonId::RightUp].held, wub = buttons[ButtonId::RightDown].held;
  handsOff &= lead || wub;
  engine.controls = {lead && !handsOff, wub && !handsOff, flow.tilt.x, -flow.tilt.y};
  if (flow.filter.jolt(flow.rates, flow.acceleration) > 1.1f && now - shakenAt > 700) {
    shakenAt = now;
    engine.fill();
    announce("FILL!", now);
  }
  feed(flow.elapsedMs);
}

void banner(Adafruit_SSD1306 &d, const char *text, int size = 1) {
  const int width = strlen(text) * 6 * size + 5, height = 8 * size + 4;
  d.fillRect(32 - width / 2 - 1, 101 - height / 2, width + 2, height + 2, Black);
  d.fillRect(32 - width / 2, 102 - height / 2, width, height, White);
  d.setTextColor(Black);
  Ui::centered(d, 104 - height / 2, text, size);
  d.setTextColor(White);
}

void tinyHint(Adafruit_SSD1306 &d, int x, int y, ButtonId id, const char *text) {
  Ui::pad(d, x, y, Ui::only(id));
  Ui::tiny(d, x + 12, y + 2, text);
}

void drawEditor(Adafruit_SSD1306 &d, uint32_t now) {
  view.drawEditor(d.getBuffer(), engine, row, at, now - lastDraw);
  lastDraw = now;
  const bool news = notice && now - noticeAt < NoticeMs;
  d.fillRect(0, View::NameTop, 64, View::NameBottom - View::NameTop, White);
  d.setTextColor(Black);
  Ui::centered(d, View::NameTop + 2, news ? notice : rowNames[row]);
  d.setTextColor(White);
  tinyHint(d, 1, 102, ButtonId::LeftUp, "BACK");
  tinyHint(d, 1, 112, ButtonId::LeftDown, "NEXT");
  tinyHint(d, 35, 102, ButtonId::RightUp, "DRUM");
  tinyHint(d, 35, 112, ButtonId::RightDown, "HIT");
  Ui::tiny(d, 0, 122, now / 2500 % 2 ? "HOLD HIT = CLEAR" : "HOLD DRUM = DONE");
}

void drawPlaying(Adafruit_SSD1306 &d) {
  const uint32_t now = millis();
  if (engine.editing)
    return drawEditor(d, now);
  view.draw(d.getBuffer(), engine, now - lastDraw);
  lastDraw = now;
  if (engine.breath)
    return;
  if (engine.dropSteps > Synth::Bar + 8)
    banner(d, "DROP", 2);
  else if (engine.build > 0.2f)
    banner(d, engine.build < 1 ? "LET GO..." : now / 90 % 2 ? "LET GO!" : "NOW!");
  else if (engine.build > 0)
    banner(d, "HOLD...");
  else if (notice && now - noticeAt < NoticeMs)
    banner(d, notice);

  if (engine.recording) {
    d.fillRect(46, 8, 18, 9, Black);
    if (now / 250 % 2)
      d.fillCircle(49, 12, 2, White);
    Ui::tiny(d, 53, 10, "REC");
  }
  if (playedMs < TipMs * TipCount) {
    d.fillRect(0, 121, 64, 7, Black);
    const char *tip = tips[playedMs / TipMs];
    Ui::tiny(d, 32 - strlen(tip) * 2, 122, tip);
  }
}

void draw(Adafruit_SSD1306 &d) {
  if (flow.screen == TiltGame::Playing)
    return drawPlaying(d);
  if (flow.screen == TiltGame::Title) {
    drawTitle(d.getBuffer(), millis(), 25);
    d.setTextSize(2);
    for (int i = 0; i <= 9; ++i) { // a black outline lets the waves run behind it
      d.setTextColor(i == 9 ? White : Black);
      d.setCursor(i == 9 ? 3 : 2 + i % 3, i == 9 ? 6 : 5 + i / 3);
      d.print(F("SYNTH"));
    }
    d.setTextSize(1);
    Ui::buttonMap(d, 28, "BEAT", "LEAD", "VIBE", "WUB");
    if (Settings::sound())
      Ui::hint(d, 91, ButtonId::RightUp, vibes[chosen].name);
    else
      Ui::centered(d, 91, "SOUND OFF");
  }
  flow.drawControls(d);
}
}

extern const App synthApp = {"Synth", Icons::Synth, open, update, draw,
                             close, pause, nullptr, keepAwake};
