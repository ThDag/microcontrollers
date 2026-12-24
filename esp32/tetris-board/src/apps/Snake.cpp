#include "Snake.h"
#include "App.h"
#include "Icons.h"
#include "Store.h"
#include "Ui.h"

namespace {
using namespace Snake;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr int CellSize = 5, Left = 2, Top = 24;

enum class Screen { Title, Playing, Paused, Result };
Screen screen;
Game game;
uint32_t best, lastUpdate, endedAt;
bool wrap, record;

// Each wall setting has its own record.
const char *bestKey() { return wrap ? "snakeOpen" : "snake"; }

void open() {
  wrap = Store::get("snakeWrap");
  best = Store::get(bestKey());
  screen = Screen::Title;
}

void start() {
  game.start(esp_random(), wrap);
  screen = Screen::Playing;
}

void pause() {
  if (screen == Screen::Playing)
    screen = Screen::Paused;
}

void play(const Buttons &buttons, uint32_t now, uint32_t elapsed) {
  if (buttons[ButtonId::LeftUp].pressed)
    game.turn({-1, 0});
  if (buttons[ButtonId::LeftDown].pressed)
    game.turn({0, 1});
  if (buttons[ButtonId::RightUp].pressed)
    game.turn({0, -1});
  if (buttons[ButtonId::RightDown].pressed)
    game.turn({1, 0});
  game.step(elapsed);

  if (game.crashed || game.won) {
    screen = Screen::Result;
    endedAt = now;
    record = game.score() > static_cast<int>(best);
    if (record) {
      best = game.score();
      Store::put(bestKey(), best);
    }
  }
}

void update(const Buttons &buttons, uint32_t now) {
  const uint32_t elapsed = min<uint32_t>(now - lastUpdate, 100);
  lastUpdate = now;
  const bool go = buttons[ButtonId::RightDown].pressed;
  const bool other = buttons[ButtonId::RightUp].pressed;
  switch (screen) {
    case Screen::Playing:
      return play(buttons, now, elapsed);
    case Screen::Paused:
      if (go)
        screen = Screen::Playing;
      else if (other)
        start();
      return;
    case Screen::Result:
      if (now - endedAt < 900)
        return;
      if (go)
        start();
      else if (other)
        screen = Screen::Title;
      return;
    case Screen::Title:
      if (go) {
        start();
      } else if (other) {
        wrap = !wrap;
        Store::put("snakeWrap", wrap);
        best = Store::get(bestKey());
      }
  }
}

void drawGame(Adafruit_SSD1306 &d) {
  Ui::tiny(d, 1, 0, "SCORE");
  Ui::tiny(d, 40, 0, "BEST");
  d.setCursor(1, 9);
  d.print(game.score());
  d.setCursor(40, 9);
  d.print(best);

  if (!game.wrap) {
    d.drawRect(Left - 2, Top - 2, Columns * CellSize + 3, Rows * CellSize + 3, White);
  } else {
    for (int x = 0; x < 63; x += 4) { // dotted edges can be crossed
      d.drawPixel(x, Top - 2, White);
      d.drawPixel(x, Top + Rows * CellSize, White);
    }
    for (int y = Top - 2; y < Top + Rows * CellSize; y += 4) {
      d.drawPixel(0, y, White);
      d.drawPixel(62, y, White);
    }
  }

  for (int i = 0; i < game.length; ++i) {
    const Point p = game.body[i];
    const int x = Left + p.x * CellSize, y = Top + p.y * CellSize;
    d.fillRect(x, y, 4, 4, White);
    if (i + 1 == game.length)
      break;
    // Join neighbors so the body reads as one line, except across an edge.
    const int dx = game.body[i + 1].x - p.x, dy = game.body[i + 1].y - p.y;
    if (abs(dx) + abs(dy) == 1)
      d.fillRect(x + (dx > 0 ? 4 : dx), y + (dy > 0 ? 4 : dy), dx ? 1 : 4, dy ? 1 : 4, White);
  }
  const Point head = game.body[0];
  d.drawPixel(Left + head.x * CellSize + 1 + (game.heading.x > 0),
              Top + head.y * CellSize + 1 + (game.heading.y > 0), Black);

  if (!game.won) {
    const int x = Left + game.food.x * CellSize, y = Top + game.food.y * CellSize;
    d.drawRect(x, y + 1, 4, 2, White);
    d.drawRect(x + 1, y, 2, 4, White);
    if (millis() / 250 % 2)
      d.fillRect(x + 1, y + 1, 2, 2, Black);
  }
}

void draw(Adafruit_SSD1306 &d) {
  if (screen == Screen::Title) {
    Ui::icon(d, 16, 0, Icons::Snake, 2);
    Ui::centered(d, 36, "SNAKE");
    Ui::buttonMap(d, 48, "LEFT", "UP", "DOWN", "RIGHT");
    Ui::centered(d, 82, wrap ? "D1 No walls" : "D1 Walls");
    char text[16];
    snprintf(text, sizeof(text), "BEST %lu", static_cast<unsigned long>(best));
    Ui::centered(d, 97, text);
    Ui::prompt(d, "D4 START");
    return;
  }
  // Leave the crash on screen for a moment before the score.
  if (screen == Screen::Result && millis() - endedAt >= 900) {
    Ui::centered(d, 10, game.won ? "YOU WIN!" : record ? "NEW BEST!" : "GAME OVER");
    d.drawFastHLine(5, 23, 54, White);
    Ui::centered(d, 32, "SCORE");
    Ui::centered(d, 44, uint32_t(game.score()), 2);
    Ui::centered(d, 68, "BEST");
    Ui::centered(d, 79, best);
    Ui::centered(d, 97, "D1 Title");
    Ui::prompt(d, "D4 RETRY");
    return;
  }
  if (screen != Screen::Result || (millis() - endedAt) / 110 % 2 == 0)
    drawGame(d);
  if (screen == Screen::Paused)
    Ui::paused(d);
}
}

extern const App snakeApp = {"Snake", Icons::Snake, open, update, draw, nullptr, pause};
