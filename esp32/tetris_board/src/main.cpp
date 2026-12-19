#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <Wire.h>
#include <cstdio>
#include <cstring>

// ---------- Wiring: Deneyap board pin names ----------
constexpr uint8_t LEFT_PIN = D6;
constexpr uint8_t RIGHT_PIN = D8;
constexpr uint8_t TURN_PIN = D1;
constexpr uint8_t DROP_PIN = D4;

// Connect each button between its pin and GND.
// Connect OLED to the board pins labeled SDA and SCL.
constexpr uint8_t SDA_PIN = SDA;
constexpr uint8_t SCL_PIN = SCL;
constexpr uint8_t OLED_ADDRESS = 0x3C;

// 1 or 3 = portrait orientation.
constexpr uint8_t SCREEN_ROTATION = 3;

// Physical OLED dimensions remain 128 × 64.
Adafruit_SSD1306 display(128, 64, &Wire, -1);

// Logical screen after rotation: 64 × 128.
// Board: 10 columns × 20 rows, with 6-pixel cells.
constexpr int COLS = 10;
constexpr int ROWS = 20;
constexpr int CELL = 6;
constexpr int BOARD_X = 2;
constexpr int BOARD_Y = 4;

bool board[ROWS][COLS] = {};

enum class State { TITLE, PLAYING, GAME_OVER };

State state = State::TITLE;

uint32_t score = 0;
uint32_t bestScore = 0; // Resets when power is removed.
uint32_t lines = 0;
uint32_t lastFall = 0;
uint32_t lastFrame = 0;
uint32_t gameOverTime = 0;

// ---------- Debounced buttons ----------

struct Button {
  uint8_t pin;
  bool raw = false;
  bool held = false;
  bool pressed = false;
  bool repeating = false;
  uint32_t changedAt = 0;
  uint32_t repeatAt = 0;

  explicit Button(uint8_t p) : pin(p) {}

  void begin() { pinMode(pin, INPUT_PULLUP); }

  void update(uint32_t now) {
    pressed = false;
    bool reading = digitalRead(pin) == LOW;

    if (reading != raw) {
      raw = reading;
      changedAt = now;
    }

    if (raw != held && uint32_t(now - changedAt) >= 25) {
      held = raw;

      if (held) {
        pressed = true;
        repeating = false;
        repeatAt = now;
      }
    }
  }

  bool action(uint32_t now, bool allowRepeat) {
    if (pressed)
      return true;
    if (!allowRepeat || !held)
      return false;

    uint32_t interval = repeating ? 85 : 280;

    if (uint32_t(now - repeatAt) >= interval) {
      repeatAt = now;
      repeating = true;
      return true;
    }

    return false;
  }
};

Button leftButton(LEFT_PIN);
Button rightButton(RIGHT_PIN);
Button turnButton(TURN_PIN);
Button dropButton(DROP_PIN);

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

void endGame() {
  state = State::GAME_OVER;
  gameOverTime = millis();

  if (score > bestScore)
    bestScore = score;
}

void spawnPiece() {
  active.type = nextType;
  active.rotation = 0;
  active.x = 3;
  active.y = 0;

  nextType = takePiece();
  lastFall = millis();

  if (!fits(active))
    endGame();
}

void startGame() {
  memset(board, 0, sizeof(board));

  score = 0;
  lines = 0;
  bagIndex = 7;
  state = State::PLAYING;

  // The time of the start press varies the piece sequence.
  randomSeed(micros());

  nextType = takePiece();
  spawnPiece();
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

void lockPiece() {
  // Check every cell before writing to the board.
  for (int i = 0; i < 4; ++i) {
    int x, y;
    cellPosition(active, i, x, y);

    if (y < 0) {
      endGame();
      return;
    }
  }

  for (int i = 0; i < 4; ++i) {
    int x, y;
    cellPosition(active, i, x, y);
    board[y][x] = true;
  }

  clearLines();
  spawnPiece();
}

void fallOneRow() {
  Piece candidate = active;
  ++candidate.y;

  if (fits(candidate)) {
    active = candidate;
  } else {
    lockPiece();
  }
}

void hardDrop() {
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
  lockPiece();
}

// ---------- Display ----------

void drawCell(int x, int y) {
  if (x < 0 || x >= COLS || y < 0 || y >= ROWS)
    return;

  // One-pixel gaps keep adjacent blocks distinguishable.
  display.fillRect(BOARD_X + x * CELL, BOARD_Y + y * CELL, CELL - 1, CELL - 1,
                   SSD1306_WHITE);
}

void drawGame() {
  display.drawRect(BOARD_X - 1, BOARD_Y - 1, COLS * CELL + 2, ROWS * CELL + 2,
                   SSD1306_WHITE);

  for (int y = 0; y < ROWS; ++y) {
    for (int x = 0; x < COLS; ++x) {
      if (board[y][x])
        drawCell(x, y);
    }
  }

  for (int i = 0; i < 4; ++i) {
    int x, y;
    cellPosition(active, i, x, y);
    drawCell(x, y);
  }
}

void centeredText(int y, const char *text) {
  int16_t x1, y1;
  uint16_t width, height;

  display.getTextBounds(text, 0, 0, &x1, &y1, &width, &height);
  display.setCursor((display.width() - static_cast<int>(width)) / 2 - x1, y);
  display.print(text);
}

void centeredNumber(int y, uint32_t value) {
  char buffer[11];
  snprintf(buffer, sizeof(buffer), "%lu", static_cast<unsigned long>(value));
  centeredText(y, buffer);
}

void render() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setTextWrap(false);

  if (state == State::PLAYING) {
    drawGame();
  } else {
    display.drawRect(0, 0, 64, 128, SSD1306_WHITE);

    if (state == State::TITLE) {
      centeredText(16, "TETRIS");
      display.drawFastHLine(8, 30, 48, SSD1306_WHITE);

      // Decorative T piece.
      display.fillRect(29, 45, 7, 7, SSD1306_WHITE);
      display.fillRect(21, 53, 7, 7, SSD1306_WHITE);
      display.fillRect(29, 53, 7, 7, SSD1306_WHITE);
      display.fillRect(37, 53, 7, 7, SSD1306_WHITE);

      centeredText(87, "PRESS");
      centeredText(100, "DROP");
      centeredText(113, "TO START");
    } else {
      centeredText(10, "GAME OVER");
      display.drawFastHLine(5, 23, 54, SSD1306_WHITE);

      centeredText(32, "SCORE");
      centeredNumber(44, score);

      centeredText(62, "BEST");
      centeredNumber(74, bestScore);

      centeredText(99, "DROP TO");
      centeredText(112, "RETRY");
    }
  }

  display.display();
}

// ---------- Setup and main loop ----------

void setup() {
  Serial.begin(115200);

  leftButton.begin();
  rightButton.begin();
  turnButton.begin();
  dropButton.begin();

  Wire.begin(SDA_PIN, SCL_PIN);

  Wire.beginTransmission(OLED_ADDRESS);

  if (Wire.endTransmission() != 0) {
    Serial.println(
        "OLED not found. Check SDA/SCL wiring and address 0x3C/0x3D.");

    while (true)
      delay(1000);
  }

  // Preserve the Wire pins configured above.
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS, true, false)) {
    Serial.println("OLED framebuffer allocation failed.");

    while (true)
      delay(1000);
  }

  display.setRotation(SCREEN_ROTATION);
  render();

  Serial.println("Tetris ready. Press DROP to start.");
}

void loop() {
  uint32_t now = millis();

  leftButton.update(now);
  rightButton.update(now);
  turnButton.update(now);
  dropButton.update(now);

  if (state == State::TITLE) {
    if (dropButton.pressed)
      startGame();
  } else if (state == State::GAME_OVER) {
    // Require a new press after the game-over guard.
    if (uint32_t(now - gameOverTime) >= 500 && dropButton.pressed) {
      startGame();
    }
  } else {
    bool left = leftButton.action(now, true);
    bool right = rightButton.action(now, true);

    // Holding both directions cancels horizontal movement.
    if (left && !rightButton.held)
      moveHorizontal(-1);
    if (right && !leftButton.held)
      moveHorizontal(1);

    if (turnButton.pressed)
      rotateCounterclockwise();

    if (dropButton.pressed) {
      hardDrop();
    } else if (uint32_t(now - lastFall) >= fallInterval()) {
      lastFall = now;
      fallOneRow();
    }
  }

  // About 30 screen updates per second.
  if (uint32_t(now - lastFrame) >= 33) {
    lastFrame = now;
    render();
  }

  delay(1);
}
