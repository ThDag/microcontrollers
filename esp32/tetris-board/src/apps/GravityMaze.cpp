#include "GravityMaze.h"
#include "TiltGame.h"
#include "Icons.h"
#include "Sound.h"
#include "Ui.h"
#include <initializer_list>

namespace {
using namespace Maze;
constexpr int Left = 2, Top = 10;
using Ui::centered;
using Ui::prompt;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
TiltGame game;
Run run;
int course, unlocked;
bool record, braking;
uint32_t bestTime;

using Sound::Note;
constexpr Note Gem[] = {{1760, 45}, {2637, 80}};
constexpr Note LastGem[] = {{1760, 45}, {2217, 45}, {2637, 45}, {3520, 140}};
constexpr Note Fall[] = {{1568, 40}, {1319, 40}, {1047, 40}, {784, 40}, {523, 40}, {330, 90}};
constexpr Note Finish[] = {{1568, 70}, {2093, 70}, {2637, 70}, {3136, 200}};
constexpr float Knock = 15; // pixels per second. Resting on a wall stays below.

void open() {
  game.open();
  unlocked = 0;
  while (unlocked + 1 < levelCount && game.records.getUInt(levels[unlocked].name))
    ++unlocked;
  course = unlocked;
}

void close() { game.close(); }
void pause() { game.pause(); }
bool keepAwake() { return game.screen == TiltGame::Playing; }

void update(const Buttons &buttons, uint32_t now) {
  const bool advancing = game.screen == TiltGame::Result;
  const TiltGame::Event event = game.update(buttons, now);
  if (event == TiltGame::Option)
    course = (course + 1) % (unlocked + 1);
  if (event == TiltGame::Start) {
    if (advancing)
      course = (course + 1) % levelCount;
    run.start(course);
  }
  if (game.screen != TiltGame::Playing)
    return;
  braking = buttons[ButtonId::RightDown].held;
  const int gems = run.count, falls = run.falls;
  run.step(game.tilt, braking, game.elapsedMs);
  if (run.falls != falls)
    Sound::play(Fall, Sound::Important);
  else if (run.count != gems && run.unlocked())
    Sound::play(LastGem);
  else if (run.count != gems)
    Sound::play(Gem);
  else if (run.bump > Knock)
    Sound::tone(300 + 5 * fminf(run.bump, 100), 10, Sound::Quiet);
  if (run.won) {
    game.finish(now);
    bestTime = game.records.getUInt(run.level->name);
    record = !bestTime || run.timeMs < bestTime;
    if (record) {
      bestTime = run.timeMs;
      game.records.putUInt(run.level->name, bestTime);
    }
    if (record)
      Sound::play(Sound::Record, Sound::Important);
    else
      Sound::play(Finish, Sound::Important);
    if (course == unlocked && unlocked + 1 < levelCount)
      ++unlocked;
  }
}

void diamond(Adafruit_SSD1306 &d, int x, int y, bool filled) {
  for (int i = -3; i <= 3; ++i) {
    int r = 3 - abs(i);
    d.drawFastHLine(x - r, y + i, 2 * r + 1, White);
  }
  if (!filled) {
    d.drawFastHLine(x - 1, y, 3, Black);
    d.drawFastVLine(x, y - 1, 3, Black);
  }
}

void drawTime(Adafruit_SSD1306 &d, int x, int y, uint32_t ms) {
  d.setCursor(x, y);
  if (ms < 100000) {
    d.print(ms / 1000);
    d.print('.');
    d.print(ms / 100 % 10);
  } else {
    d.print(ms / 1000);
  }
}

void board(Adafruit_SSD1306 &d) {
  d.setCursor(2, 0);
  d.print(course + 1);
  for (int i = 0; i < GemCount; ++i)
    diamond(d, 13 + i * 9, 3, i < run.count);
  drawTime(d, 39, 0, run.timeMs);
  d.drawRect(Left, Top, Width + 1, Height + 1, White);
  for (Wall wall : run.level->walls) {
    if (wall.empty())
      break;
    const int x = Left + wall.x1 * Cell, y = Top + wall.y1 * Cell;
    const int endX = Left + wall.x2 * Cell, endY = Top + wall.y2 * Cell;
    d.drawLine(x, y, endX, endY, White);
    d.fillRect(x - 1, y - 1, 3, 3, White);
    d.fillRect(endX - 1, endY - 1, 3, 3, White);
  }
  const bool blink = (millis() / 250) % 2;
  for (int i = 0; i < Rows * Columns; ++i) {
    const Point p = center(i);
    const int x = Left + p.x, y = Top + p.y;
    const char object = run.level->tiles[i];
    if (object == '*' && !run.collected(i)) {
      diamond(d, x, y, blink);
    } else if (object == 'O') {
      d.drawCircle(x, y, 4, White);
      d.drawLine(x - 1, y - 1, x + 1, y + 1, White);
      d.drawLine(x + 1, y - 1, x - 1, y + 1, White);
    } else if (object == 'F') {
      for (int j = 0; j < 16; ++j)
        if ((j + j / 4) % 2)
          d.fillRect(x - 4 + (j % 4) * 2, y - 4 + (j / 4) * 2, 2, 2, White);
      if (run.unlocked() && blink)
        d.drawRect(x - 5, y - 5, 11, 11, White);
    }
  }
  if (run.sparkleMs) {
    const int x = Left + run.checkpoint.x, y = Top + run.checkpoint.y;
    const int r = 3 + (320 - run.sparkleMs) / 50;
    for (int side : {-1, 1}) {
      d.drawPixel(x + side * r, y - r, White);
      d.drawPixel(x + side * r, y + r, White);
    }
  }
  const int x = Left + lroundf(run.ball.x), y = Top + lroundf(run.ball.y);
  const int radius = run.sinkingMs ? run.sinkingMs / 150 : 3;
  d.fillCircle(x, y, radius, White);
  if (radius == 3)
    d.drawPixel(x - 1, y - 1, Black);
  const char *hint = run.sinkingMs ? "+3 SEC" : run.unlocked() ? "TO FINISH"
                   : braking ? "BRAKING" : "GET 3 GEMS";
  if (run.timeMs < 1600)
    Ui::menuHint(d, 121);
  else
    centered(d, 121, hint);
}

void draw(Adafruit_SSD1306 &d) {
  if (game.screen == TiltGame::Playing) {
    board(d);
  } else if (game.screen == TiltGame::Result) {
    const bool last = course + 1 == levelCount;
    centered(d, 4, last ? "ALL CLEAR!" : "CLEAR", last ? 1 : 2);
    centered(d, 23, run.level->name);
    const int medals = 1 + (!run.falls) + (run.timeMs <= run.level->par * 1000u);
    for (int i = 0; i < 3; ++i)
      diamond(d, 20 + 12 * i, 38, i < medals);
    d.setCursor(3, 49);
    d.print(F("TIME"));
    drawTime(d, 33, 49, run.timeMs);
    d.setCursor(3, 60);
    d.print(F("BEST"));
    drawTime(d, 33, 60, bestTime);
    d.setCursor(3, 71);
    d.print(F("PAR  "));
    d.print(run.level->par);
    centered(d, 84, record ? "NEW BEST!" : "NICE ROLL");
    Ui::hint(d, 98, ButtonId::RightUp, "Title");
    prompt(d, last ? "AGAIN" : "NEXT");
  } else {
    if (game.screen == TiltGame::Title) {
      centered(d, 1, "GRAVITY");
      centered(d, 13, "MAZE", 2);
      centered(d, 34, levels[course].name);
      char label[12];
      snprintf(label, sizeof(label), "Map %d", course + 1);
      if (unlocked)
        Ui::hint(d, 46, ButtonId::RightUp, label);
      else
        centered(d, 46, label);
    }
    game.drawControls(d);
    Ui::hint(d, 91, ButtonId::RightDown, "Brake");
  }
}
}

extern const App gravityMazeApp = {"Grav Maze", Icons::Maze, open, update, draw,
                             close, pause, nullptr, keepAwake};
