#include "Snake.h"
#include "App.h"
#include "GameFlow.h"
#include "Icons.h"
#include "Sound.h"
#include "Store.h"
#include "Ui.h"

namespace {
using namespace Snake;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr int CellSize = 5, Left = 2, Top = 24;
constexpr Sound::Note Eat[] = {{1568, 35}, {2349, 55}};

GameFlow flow;
Game game;
uint32_t best;
bool wrap, record;

// Each wall setting has its own record.
const char *bestKey() { return wrap ? "snakeOpen" : "snake"; }

void open() {
  wrap = Store::get("snakeWrap");
  best = Store::get(bestKey());
  flow.open(millis());
}

void pause() { flow.pause(); }

void turn(const ButtonInput &button, Point direction) {
  if (!button.pressed)
    return;
  game.turn(direction);
  Sound::tone(988, 10, Sound::Quiet);
}

void play(const Buttons &buttons, uint32_t now) {
  turn(buttons[ButtonId::LeftUp], {-1, 0});
  turn(buttons[ButtonId::LeftDown], {0, 1});
  turn(buttons[ButtonId::RightUp], {0, -1});
  turn(buttons[ButtonId::RightDown], {1, 0});
  const int score = game.score();
  game.step(flow.elapsedMs);
  if (game.score() != score)
    Sound::play(Eat);

  if (game.crashed || game.won) {
    flow.finish(now, 900); // time to see what went wrong
    record = game.score() > static_cast<int>(best);
    if (record) {
      best = game.score();
      Store::put(bestKey(), best);
    }
    Sound::result(record);
  }
}

void update(const Buttons &buttons, uint32_t now) {
  const GameFlow::Screen before = flow.screen;
  const GameFlow::Event event = flow.update(buttons, now);
  Sound::screenChange(before, flow, event);
  if (before == GameFlow::Playing) {
    play(buttons, now);
  } else if (event == GameFlow::Start) {
    game.start(esp_random(), wrap);
  } else if (event == GameFlow::Option) {
    wrap = !wrap;
    Store::put("snakeWrap", wrap);
    best = Store::get(bestKey());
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
  if (flow.screen == GameFlow::Title) {
    Ui::sprite(d, 16, 0, 16, Icons::Snake, 2);
    Ui::centered(d, 34, "SNAKE");
    Ui::buttonMap(d, 44, "LEFT", "UP", "DOWN", "RIGHT");
    Ui::hint(d, 78, ButtonId::RightUp, wrap ? "No walls" : "Walls");
    Ui::best(d, 90, best);
    Ui::menuHint(d, 102);
    Ui::prompt(d, "START");
    return;
  }
  if (flow.screen == GameFlow::Result && !flow.settling(millis())) {
    Ui::title(d, game.won ? "YOU WIN!" : record ? "NEW BEST!" : "GAME OVER");
    Ui::centered(d, 28, "SCORE");
    Ui::centered(d, 40, uint32_t(game.score()), 2);
    Ui::best(d, 80, best);
    Ui::hint(d, 97, ButtonId::RightUp, "Title");
    Ui::prompt(d, "RETRY");
    return;
  }
  if (flow.screen != GameFlow::Result || millis() / 110 % 2 == 0)
    drawGame(d);
  if (flow.screen == GameFlow::Paused)
    Ui::paused(d);
}
}

extern const App snakeApp = {"Snake", Icons::Snake, open, update, draw, nullptr, pause};
