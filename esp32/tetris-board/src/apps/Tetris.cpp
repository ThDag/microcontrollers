#include "Tetris.h"
#include "App.h"
#include "Icons.h"
#include "Store.h"
#include "Ui.h"

namespace {
using namespace Tetris;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr int CellSize = 5, Left = 1, Top = 26, Side = 54;
constexpr uint32_t SwapHoldMs = 300;
constexpr char BestKey[] = "tetris";

enum class Screen { Title, Playing, Paused, Result };
Screen screen;
Game game;
uint32_t best, lastUpdate, endedAt;
bool record, swapArmed;

void open() {
  best = Store::get(BestKey);
  screen = Screen::Title;
}

void start() {
  game.start(esp_random());
  swapArmed = false;
  screen = Screen::Playing;
}

void pause() {
  if (screen == Screen::Playing)
    screen = Screen::Paused;
}

void play(const Buttons &buttons, uint32_t now, uint32_t elapsed) {
  const ButtonInput &left = buttons[ButtonId::LeftUp];
  const ButtonInput &right = buttons[ButtonId::LeftDown];
  const ButtonInput &turn = buttons[ButtonId::RightUp];
  if (left.action() && !right.held)
    game.move(-1);
  if (right.action() && !left.held)
    game.move(1);
  // A tap turns at once. Keep holding to swap the piece instead.
  if (turn.pressed) {
    game.rotate();
    swapArmed = true;
  } else if (swapArmed && turn.heldFor(now) >= SwapHoldMs) {
    game.swapHeld();
    swapArmed = false;
  }
  if (buttons[ButtonId::RightDown].pressed)
    game.hardDrop();
  else
    game.step(elapsed);

  if (game.over) {
    screen = Screen::Result;
    endedAt = now;
    record = game.score > best;
    if (record) {
      best = game.score;
      Store::put(BestKey, best);
    }
  }
}

void update(const Buttons &buttons, uint32_t now) {
  const uint32_t elapsed = min<uint32_t>(now - lastUpdate, 100);
  lastUpdate = now;
  const bool go = buttons[ButtonId::RightDown].pressed;
  switch (screen) {
    case Screen::Playing:
      return play(buttons, now, elapsed);
    case Screen::Paused:
      if (go)
        screen = Screen::Playing;
      else if (buttons[ButtonId::RightUp].pressed)
        start();
      return;
    case Screen::Result:
      if (now - endedAt < 600)
        return;
    // fall through
    case Screen::Title:
      if (go)
        start();
  }
}

void preview(Adafruit_SSD1306 &d, int y, int8_t type) {
  const Piece piece = {type, 0, 0, 0};
  const int x = type == 0 || type == 1 ? Side : Side + 1;
  for (int i = 0; i < 4; ++i) {
    const Cell c = piece.cell(i);
    d.fillRect(x + c.x * 2, y + c.y * 2, 2, 2, White);
  }
}

void drawPiece(Adafruit_SSD1306 &d, const Piece &piece, bool solid) {
  for (int i = 0; i < 4; ++i) {
    const Cell c = piece.cell(i);
    if (c.y < Hidden)
      continue;
    const int x = Left + c.x * CellSize, y = Top + (c.y - Hidden) * CellSize;
    if (solid)
      d.fillRect(x, y, 4, 4, White);
    else
      d.drawRect(x, y, 4, 4, White);
  }
}

void drawGame(Adafruit_SSD1306 &d) {
  Ui::tiny(d, 0, 0, "SCORE");
  d.setCursor(0, 8);
  d.print(game.score);
  char text[12];
  snprintf(text, sizeof(text), "LV %d", game.level());
  Ui::tiny(d, 44, 0, text);
  snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(game.lines));
  Ui::tiny(d, 44, 10, text);

  d.drawRect(Left - 1, Top - 2, Columns * CellSize + 2, 103, White);
  for (int y = Hidden; y < Rows; ++y) {
    const int top = Top + (y - Hidden) * CellSize;
    if (game.fullRows & (1UL << y)) {
      // Full rows shrink toward the middle before they disappear.
      const int half = 25 * game.clearingMs / ClearMs;
      d.fillRect(Left + 25 - half, top, 2 * half, 4, White);
      continue;
    }
    for (int x = 0; x < Columns; ++x) {
      if (game.filled(x, y))
        d.fillRect(Left + x * CellSize, top, 4, 4, White);
    }
  }
  if (!game.clearing()) {
    drawPiece(d, game.ghost(), false);
    drawPiece(d, game.active, true);
  }

  Ui::tiny(d, Side - 1, 26, "NXT");
  for (int i = 0; i < Upcoming; ++i)
    preview(d, 35 + i * 9, game.next[i]);
  Ui::tiny(d, Side - 1, 102, "HLD");
  if (game.held >= 0)
    preview(d, 111, game.held);
}

void draw(Adafruit_SSD1306 &d) {
  if (screen == Screen::Title) {
    Ui::icon(d, 16, 2, Icons::Tetris, 2);
    Ui::centered(d, 40, "TETRIS");
    Ui::buttonMap(d, 54, "LEFT", "TURN", "RIGHT", "DROP");
    Ui::centered(d, 87, "BEST");
    Ui::centered(d, 98, best);
    Ui::prompt(d, "D4 START");
    return;
  }
  if (screen == Screen::Result) {
    Ui::centered(d, 6, record ? "NEW BEST!" : "GAME OVER");
    d.drawFastHLine(5, 18, 54, White);
    Ui::centered(d, 26, "SCORE");
    Ui::centered(d, 38, game.score, game.score < 100000 ? 2 : 1);
    Ui::centered(d, 60, "LINES");
    Ui::centered(d, 71, game.lines);
    Ui::centered(d, 85, "BEST");
    Ui::centered(d, 96, best);
    Ui::prompt(d, "D4 RETRY");
    return;
  }
  drawGame(d);
  if (screen == Screen::Paused)
    Ui::paused(d);
}
}

extern const App tetrisApp = {"Tetris", Icons::Tetris, open, update, draw, nullptr, pause};
