#include "Synth.h"
#include "App.h"
#include "Icons.h"
#include "Settings.h"
#include "Sound.h"
#include "Speaker.h"
#include "SynthView.h"
#include "TiltGame.h"
#include "Ui.h"

namespace {
using namespace Synth;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr uint32_t RecordHoldMs = 350, NoticeMs = 1100, TipMs = 4500;

// Up to 16 letters.
constexpr const char *tips[] = {"TILT PICKS NOTES", "TIP = BRIGHTER", "HOLD BOTH RIGHT",
                                "LET GO TO DROP", "SHAKE FOR A FILL", "HOLD BEAT TO REC"};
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

void open() { flow.open(); }

void hush() {
  Speaker::end();
  speaking = false;
}

void close() {
  hush();
  flow.close();
}

void pause() { flow.pause(); }
bool keepAwake() { return flow.screen == TiltGame::Playing; }

void announce(const char *text, uint32_t now) {
  notice = text;
  noticeAt = now;
}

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
  if (topTap && top.heldFor(now) >= RecordHoldMs)
    engine.record(true);
  if (!top.held && topTap) {
    topTap = false;
    if (engine.recording) {
      engine.record(false);
    } else {
      engine.nextBeat();
      announce(beats[engine.beat].name, now);
    }
  }
  if (!bottom.held && bottomTap) {
    bottomTap = false;
    chosen = (engine.vibe + 1) % VibeCount;
    engine.setVibe(chosen);
    announce(vibes[chosen].name, now);
  }
}

void update(const Buttons &buttons, uint32_t now) {
  const TiltGame::Screen before = flow.screen;
  const TiltGame::Event event = flow.update(buttons, now);
  if (event == TiltGame::Option)
    chosen = (chosen + 1) % VibeCount;
  if (event == TiltGame::Start) {
    engine.start(chosen);
    view.reset(engine);
    playedMs = 0;
    announce(vibes[chosen].name, now);
  }
  if (flow.screen != TiltGame::Playing)
    return hush();
  if (before != TiltGame::Playing) {
    waitingCount = 0;
    topTap = bottomTap = false;
    handsOff = true; // the button that started play is not a note
    speaking = Settings::sound() && Speaker::begin(Rate);
  }

  playedMs += flow.elapsedMs;
  leftButtons(buttons, now);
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

void drawPlaying(Adafruit_SSD1306 &d) {
  const uint32_t now = millis();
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
