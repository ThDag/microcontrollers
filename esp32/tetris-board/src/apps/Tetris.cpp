#include "Tetris.h"
#include "App.h"
#include "GameFlow.h"
#include "Icons.h"
#include "Sound.h"
#include "Store.h"
#include "Ui.h"

namespace {
using namespace Tetris;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr int CellSize = 5, Left = 1, Top = 26, Side = 54;
constexpr uint32_t SwapHoldMs = 300;
constexpr char BestKey[] = "tetris";

using Sound::Note;
constexpr Note Opening[] = {{1319, 180}, {988, 90},  {1047, 90}, {1175, 180},
                            {1047, 90},  {988, 90},  {880, 200}};
constexpr Note Turn[] = {{1480, 12}};
constexpr Note Swap[] = {{1175, 25}, {1760, 35}};
constexpr Note Land[] = {{294, 25}};
constexpr Note Drop[] = {{587, 12}, {392, 12}, {262, 30}};
constexpr Note One[] = {{1319, 50}, {1760, 90}};
constexpr Note Two[] = {{1319, 50}, {1760, 50}, {2093, 90}};
constexpr Note Three[] = {{1319, 50}, {1760, 50}, {2093, 50}, {2637, 100}};
constexpr Note Four[] = {{1319, 50}, {1568, 50}, {2093, 50}, {2637, 80}, {2093, 50}, {2637, 160}};
constexpr Note LevelUp[] = {{1047, 50}, {1319, 50}, {1568, 50}, {2093, 50}, {2637, 50}, {3136, 140}};

GameFlow flow;
Game game;
uint32_t best;
bool record, swapArmed;

void open() {
  best = Store::get(BestKey);
  flow.open(millis());
}

void start() {
  game.start(esp_random());
  swapArmed = false;
  Sound::play(Opening);
}

void pause() { flow.pause(); }

void shift(int direction) {
  if (game.move(direction))
    Sound::tone(1047, 8, Sound::Quiet);
}

void lineSound(uint32_t cleared, bool levelUp) {
  if (levelUp)
    Sound::play(LevelUp, Sound::Important);
  else if (cleared == 1)
    Sound::play(One, Sound::Important);
  else if (cleared == 2)
    Sound::play(Two, Sound::Important);
  else if (cleared == 3)
    Sound::play(Three, Sound::Important);
  else
    Sound::play(Four, Sound::Important);
}

void play(const Buttons &buttons, uint32_t now) {
  const uint32_t lines = game.lines, landed = game.landed;
  const int level = game.level();
  const ButtonInput &left = buttons[ButtonId::LeftUp];
  const ButtonInput &right = buttons[ButtonId::LeftDown];
  const ButtonInput &turn = buttons[ButtonId::RightUp];
  if (left.action() && !right.held)
    shift(-1);
  if (right.action() && !left.held)
    shift(1);
  // A tap turns at once. Keep holding to swap the piece instead.
  if (turn.pressed) {
    if (game.rotate())
      Sound::play(Turn, Sound::Quiet);
    swapArmed = true;
  } else if (swapArmed && turn.heldFor(now) >= SwapHoldMs) {
    if (game.swapHeld())
      Sound::play(Swap);
    swapArmed = false;
  }
  const bool drop = buttons[ButtonId::RightDown].pressed;
  if (drop)
    game.hardDrop();
  else
    game.step(flow.elapsedMs);

  if (game.over) {
    flow.finish(now);
    record = game.score > best;
    if (record) {
      best = game.score;
      Store::put(BestKey, best);
    }
    Sound::result(record);
  } else if (game.lines != lines) {
    lineSound(game.lines - lines, game.level() != level);
  } else if (game.landed != landed) {
    if (drop)
      Sound::play(Drop);
    else
      Sound::play(Land);
  }
}

void update(const Buttons &buttons, uint32_t now) {
  const GameFlow::Screen before = flow.screen;
  const GameFlow::Event event = flow.update(buttons, now);
  Sound::screenChange(before, flow, event);
  if (before == GameFlow::Playing)
    play(buttons, now);
  else if (event == GameFlow::Start)
    start();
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
  if (flow.screen == GameFlow::Title) {
    Ui::sprite(d, 16, 0, 16, Icons::Tetris, 2);
    Ui::centered(d, 36, "TETRIS");
    Ui::buttonMap(d, 49, "LEFT", "TURN", "RIGHT", "DROP");
    Ui::best(d, 87, best);
    Ui::menuHint(d, 102);
    Ui::prompt(d, "START");
    return;
  }
  if (flow.screen == GameFlow::Result) {
    Ui::title(d, record ? "NEW BEST!" : "GAME OVER");
    Ui::centered(d, 20, "SCORE");
    Ui::centered(d, 31, game.score, game.score < 100000 ? 2 : 1);
    Ui::centered(d, 52, "LINES");
    Ui::centered(d, 63, game.lines);
    Ui::best(d, 80, best);
    Ui::hint(d, 97, ButtonId::RightUp, "Title");
    Ui::prompt(d, "RETRY");
    return;
  }
  drawGame(d);
  if (flow.screen == GameFlow::Paused)
    Ui::paused(d);
}
}

extern const App tetrisApp = {"Tetris", Icons::Tetris, open, update, draw, nullptr, pause};
