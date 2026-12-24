#include "Jetpack.h"
#include "TiltGame.h"
#include "Icons.h"
#include "Ui.h"

namespace {
using namespace Jetpack;
using Ui::centered;
using Ui::prompt;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
TiltGame game;
Flight flight;
uint32_t best, crashAt;
bool record;

void open() {
  game.open();
  best = game.records.getUInt("jet");
}

void close() { game.close(); }
void pause() { game.pause(); }
bool keepAwake() { return game.screen == TiltGame::Playing; }

void update(const Buttons &buttons, uint32_t now) {
  if (game.update(buttons, now) == TiltGame::Start)
    flight.start(esp_random());
  if (game.screen != TiltGame::Playing)
    return;
  flight.step(game.tilt.x, buttons[ButtonId::RightDown].held, game.elapsedMs);
  if (flight.crashed) {
    crashAt = now;
    game.finish(now);
    record = flight.score() > best;
    if (record) {
      best = flight.score();
      game.records.putUInt("jet", best);
    }
  }
}

void pilot(Adafruit_SSD1306 &d, int x, int y, int lean) {
  // Helmet, reflective visor, pack and two flickering jets.
  int flame = 2 + (millis() / 70) % 4;
  d.fillRoundRect(x - 3 + lean, y - 5, 7, 6, 2, White);
  d.fillRect(x - 2 + lean, y - 3, 5, 2, Black);
  d.drawPixel(x - 1 + lean, y - 3, White);
  d.fillRect(x - 2, y + 1, 5, 3, White);
  for (int side : {-1, 1}) {
    int nozzle = x + 4 * side;
    d.drawFastVLine(nozzle, y, 4, White);
    d.drawFastVLine(nozzle, y + 5, side < 0 ? flame : 7 - flame, White);
    d.drawPixel(x + side, y + 4, White);
  }
}

void mine(Adafruit_SSD1306 &d, int x, int y) {
  d.drawFastVLine(x, y - 5, 11, White);
  d.drawFastHLine(x - 5, y, 11, White);
  d.drawLine(x - 4, y - 4, x + 4, y + 4, White);
  d.drawLine(x - 4, y + 4, x + 4, y - 4, White);
  d.fillCircle(x, y, 3, White);
  d.fillCircle(x, y, 2, Black);
  if ((millis() / 130) % 2)
    d.drawPixel(x, y, White);
}

void cave(Adafruit_SSD1306 &d) {
  // Sparse distant dust moves more slowly than the faceted rock walls.
  for (int i = 0; i < 18; ++i)
    d.drawPixel(12 + (17 * i) % 40, (i * 41 + flight.distance / 3) % 128, White);
  for (int y = 12; y < 128; ++y) {
    const Passage p = flight.passage(y);
    const int left = lroundf(p.center - p.halfWidth);
    const int right = lroundf(p.center + p.halfWidth);
    d.drawFastHLine(0, y, left + 1, White);
    d.drawFastHLine(right, y, 64 - right, White);
    int row = (128 + flight.distance - y) % 24;
    for (int x = 0; x < left - 1; ++x)
      if ((x + row) % 3 || (x + row / 2) % 7 == 0)
        d.drawPixel(x, y, Black);
    for (int x = right + 2; x < 64; ++x)
      if ((x - row) % 3 || (x - row / 2) % 7 == 0)
        d.drawPixel(x, y, Black);
  }
  for (int i = 1; i < SectionCount; ++i) {
    const Section &s = flight.sections[i];
    const int y = lroundf(flight.row(i));
    if (s.collected || y < 6 || y > 132)
      continue;
    const int x = lroundf(flight.objectX(s));
    if (s.mine) {
      mine(d, x, y);
    } else {
      const int width = 1 + abs(int(millis() / 100 % 6) - 3);
      d.drawRoundRect(x - width, y - 4, 2 * width + 1, 9, width, White);
      d.drawPixel(x, y, White);
    }
  }
}

void hud(Adafruit_SSD1306 &d) {
  d.fillRect(0, 0, 64, 12, Black);
  d.setCursor(1, 0);
  d.print(flight.score());
  for (int i = 0; i < 5; ++i) {
    int x = 35 + i * 6;
    if (flight.shield || i < int(flight.charges))
      d.fillRect(x, 1, 4, 5, White);
    else
      d.drawRect(x, 1, 4, 5, White);
  }
  const int width = lroundf(64 * flight.energy);
  if (width)
    d.fillRect(0, 9, width, flight.slowed ? 2 : 1, White);
  if (flight.distance < 60 && !flight.crashed) {
    d.fillRect(6, 115, 52, 11, Black);
    centered(d, 117, "D1 PAUSE");
  }
}

void drawBest(Adafruit_SSD1306 &d, int y) {
  char text[16];
  snprintf(text, sizeof(text), best < 100000 ? "BEST %lu" : "%lu", (unsigned long)best);
  centered(d, y, text);
}

void draw(Adafruit_SSD1306 &d) {
  if (game.screen == TiltGame::Title || game.screen == TiltGame::Paused) {
    if (game.screen == TiltGame::Title) {
      centered(d, 0, "JETPACK");
      centered(d, 11, "ESCAPE");
      pilot(d, 32, 30, 0);
      for (int i = 0; i < 8; ++i)
        d.drawPixel(5 + (i * 23) % 54, 22 + (millis() / 90 + i * 11) % 19, White);
      drawBest(d, 46);
    }
    game.drawControls(d, "D4 slow");
    return;
  }

  const int x = lroundf(flight.x);
  if (game.screen == TiltGame::Result && millis() - crashAt >= 440) {
    centered(d, 7, record ? "NEW BEST!" : "WIPEOUT");
    centered(d, 27, "SCORE");
    char text[16];
    snprintf(text, sizeof(text), "%lu", (unsigned long)flight.score());
    centered(d, 39, text, strlen(text) > 5 ? 1 : 2);
    centered(d, 66, "RINGS");
    snprintf(text, sizeof(text), "%lu", (unsigned long)flight.rings);
    centered(d, 77, text);
    drawBest(d, 95);
    prompt(d, "D4 RETRY");
    return;
  }

  cave(d);
  if (flight.crashed) {
    const float t = (millis() - crashAt) * 0.001f;
    for (int i = 0; i < 16; ++i) {
      float r = (28 + (i % 3) * 27) * t;
      d.fillCircle(x + cosf(i * 2.4f) * r, PilotY + sinf(i * 2.4f) * r + 70 * t * t,
                   t < 0.23f ? 1 : 0, White);
    }
  } else {
    const int lean = flight.vx > 25 ? 1 : flight.vx < -25 ? -1 : 0;
    pilot(d, x, PilotY, lean);
    if (flight.shield || (flight.grace > 0 && millis() / 80 % 2))
      d.drawCircle(x, PilotY, 8, White);
    if (flight.flash > 0) {
      int y = PilotY - 24 + int(flight.flash * 22);
      d.fillRect(x - 6, y - 1, 13, 9, Black);
      d.setCursor(x - 5, y);
      d.print('x');
      d.print(flight.chain);
    }
  }
  hud(d);
}
}

extern const App jetpackApp = {"Jetpack", Icons::Jetpack, open, update, draw,
                             close, pause, nullptr, keepAwake};
