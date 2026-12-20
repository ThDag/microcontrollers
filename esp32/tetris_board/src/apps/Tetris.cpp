#include "App.h"

#include <cstdio>
#include <cstring>

namespace {
// Logical screen after rotation: 64 × 128.
// Board: 10 columns × 20 rows, with 6-pixel cells.
constexpr int COLS = 10;
constexpr int ROWS = 20;
constexpr int CELL = 6;
constexpr int BOARD_X = 2;
constexpr int BOARD_Y = 4;

bool board[ROWS][COLS] = {};

enum class State { Playing, GameOver };

State state = State::Playing;

uint32_t score = 0;
uint32_t bestScore = 0; // Resets when power is removed.
uint32_t lines = 0;
uint32_t lastFall = 0;
uint32_t gameOverTime = 0;

// ---------- Pieces ----------

// I, O, T, S, Z, J, L.
// Each piece contains four occupied cells.
constexpr int8_t SHAPES[7][4][2] = {
    {{0, 1}, {1, 1}, {2, 1}, {3, 1}}, {{1, 0}, {2, 0}, {1, 1}, {2, 1}},
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}}, {{1, 0}, {2, 0}, {0, 1}, {1, 1}},
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}}, {{0, 0}, {0, 1}, {1, 1}, {2, 1}},
    {{2, 0}, {0, 1}, {1, 1}, {2, 1}}};

struct Piece {
  int type = 0;
  int rotation = 0;
  int x = 3;
  int y = 0;
};

Piece active;

int nextType = 0;
int bag[7];
int bagIndex = 7;

uint32_t level() { return lines / 10 + 1; }

uint32_t fallInterval() {
  uint32_t speedLevel = level() - 1;
  if (speedLevel > 10)
    speedLevel = 10;

  return 700 - speedLevel * 55;
}

// Each shuffled bag contains all seven pieces.
int takePiece() {
  if (bagIndex >= 7) {
    for (int i = 0; i < 7; ++i) {
      bag[i] = i;
    }

    for (int i = 6; i > 0; --i) {
      int j = random(i + 1);
      int temp = bag[i];
      bag[i] = bag[j];
      bag[j] = temp;
    }

    bagIndex = 0;
  }

  return bag[bagIndex++];
}

void cellPosition(const Piece &p, int index, int &x, int &y) {
  x = SHAPES[p.type][index][0];
  y = SHAPES[p.type][index][1];

  // The square piece does not rotate.
  if (p.type != 1) {
    int size = p.type == 0 ? 4 : 3;

    for (int r = 0; r < p.rotation; ++r) {
      int previousX = x;
      x = y;
      y = size - 1 - previousX;
    }
  }

  x += p.x;
  y += p.y;
}

bool fits(const Piece &p) {
  for (int i = 0; i < 4; ++i) {
    int x, y;
    cellPosition(p, i, x, y);

    if (x < 0 || x >= COLS || y >= ROWS)
      return false;
    if (y >= 0 && board[y][x])
      return false;
  }

  return true;
}

// ---------- Game logic ----------

void endGame(uint32_t now) {
  state = State::GameOver;
  gameOverTime = now;

  if (score > bestScore)
    bestScore = score;
}

void spawnPiece(uint32_t now) {
  active.type = nextType;
  active.rotation = 0;
  active.x = 3;
  active.y = 0;

  nextType = takePiece();
  lastFall = now;

  if (!fits(active))
    endGame(now);
}

void startGame(uint32_t now) {
  memset(board, 0, sizeof(board));

  score = 0;
  lines = 0;
  bagIndex = 7;
  state = State::Playing;

  // The time of the start press varies the piece sequence.
  randomSeed(micros());

  nextType = takePiece();
  spawnPiece(now);
}

void moveHorizontal(int direction) {
  Piece candidate = active;
  candidate.x += direction;

  if (fits(candidate))
    active = candidate;
}

void rotateCounterclockwise() {
  Piece candidate = active;
  candidate.rotation = (candidate.rotation + 1) % 4;

  // Simple horizontal wall kicks.
  const int offsets[] = {0, -1, 1, -2, 2};

  for (int offset : offsets) {
    candidate.x = active.x + offset;

    if (fits(candidate)) {
      active = candidate;
      return;
    }
  }
}

void clearLines() {
  int cleared = 0;

  for (int y = ROWS - 1; y >= 0; --y) {
    bool full = true;

    for (int x = 0; x < COLS; ++x) {
      if (!board[y][x]) {
        full = false;
        break;
      }
    }

    if (!full)
      continue;

    // Shift everything above the cleared row down.
    for (int row = y; row > 0; --row) {
      for (int x = 0; x < COLS; ++x) {
        board[row][x] = board[row - 1][x];
      }
    }

    for (int x = 0; x < COLS; ++x) {
      board[0][x] = false;
    }

    ++cleared;
    ++y; // Recheck the row that shifted into this position.
  }

  const uint16_t points[] = {0, 100, 300, 500, 800};

  score += uint32_t(points[cleared]) * level();
  lines += cleared;
}

void lockPiece(uint32_t now) {
  // Check every cell before writing to the board.
  for (int i = 0; i < 4; ++i) {
    int x, y;
    cellPosition(active, i, x, y);

    if (y < 0) {
      endGame(now);
      return;
    }
  }

  for (int i = 0; i < 4; ++i) {
    int x, y;
    cellPosition(active, i, x, y);
    board[y][x] = true;
  }

  clearLines();
  spawnPiece(now);
}

void fallOneRow(uint32_t now) {
  Piece candidate = active;
  ++candidate.y;

  if (fits(candidate)) {
    active = candidate;
  } else {
    lockPiece(now);
  }
}

void hardDrop(uint32_t now) {
  Piece candidate = active;
  int distance = 0;

  while (true) {
    ++candidate.y;

    if (!fits(candidate))
      break;

    active = candidate;
    ++distance;
  }

  score += uint32_t(distance) * 2;
  lockPiece(now);
}

// ---------- Display ----------

void drawCell(Adafruit_SSD1306 &display, int x, int y) {
  if (x < 0 || x >= COLS || y < 0 || y >= ROWS)
    return;

  // One-pixel gaps keep adjacent blocks distinguishable.
  display.fillRect(BOARD_X + x * CELL, BOARD_Y + y * CELL, CELL - 1, CELL - 1,
                   SSD1306_WHITE);
}

void drawGame(Adafruit_SSD1306 &display) {
  display.drawRect(BOARD_X - 1, BOARD_Y - 1, COLS * CELL + 2, ROWS * CELL + 2,
                   SSD1306_WHITE);

  for (int y = 0; y < ROWS; ++y) {
    for (int x = 0; x < COLS; ++x) {
      if (board[y][x])
        drawCell(display, x, y);
    }
  }

  for (int i = 0; i < 4; ++i) {
    int x, y;
    cellPosition(active, i, x, y);
    drawCell(display, x, y);
  }
}

void centeredText(Adafruit_SSD1306 &display, int y, const char *text) {
  int16_t x1, y1;
  uint16_t width, height;

  display.getTextBounds(text, 0, 0, &x1, &y1, &width, &height);
  display.setCursor((display.width() - static_cast<int>(width)) / 2 - x1, y);
  display.print(text);
}

void centeredNumber(Adafruit_SSD1306 &display, int y, uint32_t value) {
  char buffer[11];
  snprintf(buffer, sizeof(buffer), "%lu", static_cast<unsigned long>(value));
  centeredText(display, y, buffer);
}

void draw(Adafruit_SSD1306 &display) {
  if (state == State::Playing) {
    drawGame(display);
    return;
  }

  display.drawRect(0, 0, 64, 128, SSD1306_WHITE);
  centeredText(display, 10, "GAME OVER");
  display.drawFastHLine(5, 23, 54, SSD1306_WHITE);
  centeredText(display, 32, "SCORE");
  centeredNumber(display, 44, score);
  centeredText(display, 62, "BEST");
  centeredNumber(display, 74, bestScore);
  centeredText(display, 99, "D4 TO");
  centeredText(display, 112, "RETRY");
}

void open() { startGame(millis()); }

void update(const Buttons &buttons, uint32_t now) {
  const ButtonInput &drop = buttons[ButtonId::RightDown];
  if (state == State::GameOver) {
    if (now - gameOverTime >= 500 && drop.pressed)
      startGame(now);
    return;
  }

  const ButtonInput &left = buttons[ButtonId::LeftUp];
  const ButtonInput &right = buttons[ButtonId::LeftDown];
  if (left.action() && !right.held)
    moveHorizontal(-1);
  if (right.action() && !left.held)
    moveHorizontal(1);
  if (buttons[ButtonId::RightUp].pressed)
    rotateCounterclockwise();

  if (drop.pressed) {
    hardDrop(now);
  } else if (now - lastFall >= fallInterval()) {
    lastFall = now;
    fallOneRow(now);
  }
}
}

extern const App tetrisApp = {"Tetris", open, update, draw};
