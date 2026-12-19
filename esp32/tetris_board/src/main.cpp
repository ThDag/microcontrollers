#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <Wire.h>
#include <cstring>

// ---------- Change these to match your wiring ----------
constexpr uint8_t LEFT_PIN = 25;
constexpr uint8_t RIGHT_PIN = 26;
constexpr uint8_t TURN_PIN = 27;
constexpr uint8_t DROP_PIN = 32;

constexpr uint8_t SDA_PIN = 21;
constexpr uint8_t SCL_PIN = 22;
constexpr uint8_t OLED_ADDRESS = 0x3C;

// If using your existing Deneyap board configuration, you can
// replace the button numbers above with D0, D1, D4, D6.
// -------------------------------------------------------

Adafruit_SSD1306 display(128, 64, &Wire, -1);

constexpr int COLS = 10;
constexpr int ROWS = 20;
constexpr int CELL = 3;
constexpr int BOARD_X = 2;
constexpr int BOARD_Y = 2;

bool board[ROWS][COLS] = {};

enum class State { TITLE, PLAYING, GAME_OVER };
State state = State::TITLE;

uint32_t score = 0;
uint32_t bestScore = 0; // Retained until power-off/reset.
uint32_t lines = 0;
uint32_t lastFall = 0;
uint32_t lastFrame = 0;
uint32_t gameOverTime = 0;

// Debounced active-low button with optional hold-repeat.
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

// Spawn orientations: I, O, T, S, Z, J, L.
// Each piece stores its four occupied cells.
constexpr int8_t SHAPES[7][4][2] = {
    {{0, 1}, {1, 1}, {2, 1}, {3, 1}}, {{1, 0}, {2, 0}, {1, 1}, {2, 1}},
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}}, {{1, 0}, {2, 0}, {0, 1}, {1, 1}},
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}}, {{0, 0}, {0, 1}, {1, 1}, {2, 1}},
    {{2, 0}, {0, 1}, {1, 1}, {2, 1}}};

struct Piece {
  int type = 0;
  int rotation = 0; // Number of counterclockwise turns.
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

// A shuffled bag gives one of every piece before repeating.
int takePiece() {
  if (bagIndex >= 7) {
    for (int i = 0; i < 7; ++i)
      bag[i] = i;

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

  // Square does not rotate.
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
  randomSeed(micros()); // Timing of the start press varies the bag.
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

  // Simple wall kicks. These are deliberately simpler than SRS.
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

    for (int row = y; row > 0; --row) {
      for (int x = 0; x < COLS; ++x) {
        board[row][x] = board[row - 1][x];
      }
    }
    for (int x = 0; x < COLS; ++x)
      board[0][x] = false;

    ++cleared;
    ++y; // Check this row again after shifting.
  }

  const uint16_t points[] = {0, 100, 300, 500, 800};
  score += uint32_t(points[cleared]) * level();
  lines += cleared;
}

void lockPiece() {
  // Check all cells before writing anything into the board.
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

  if (fits(candidate))
    active = candidate;
  else
    lockPiece();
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

void textAt(int x, int y, const char *text) {
  display.setCursor(x, y);
  display.print(text);
}

void drawCell(int x, int y) {
  if (y < 0 || y >= ROWS)
    return;

  display.fillRect(BOARD_X + x * CELL, BOARD_Y + y * CELL, CELL, CELL,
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

  textAt(39, 0, "TETRIS");
  display.drawFastHLine(39, 9, 87, SSD1306_WHITE);

  textAt(39, 12, "PTS");
  display.setCursor(63, 12);
  display.print(score);

  textAt(39, 23, "LINES");
  display.setCursor(75, 23);
  display.print(lines);

  textAt(39, 34, "LV");
  display.setCursor(57, 34);
  display.print(level());

  textAt(39, 49, "NEXT");
  for (int i = 0; i < 4; ++i) {
    int x = SHAPES[nextType][i][0];
    int y = SHAPES[nextType][i][1];
    display.fillRect(77 + x * 4, 47 + y * 4, 3, 3, SSD1306_WHITE);
  }
}

void render() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setTextWrap(false);

  if (state == State::TITLE) {
    display.drawRect(0, 0, 128, 64, SSD1306_WHITE);
    display.setTextSize(2);
    textAt(28, 7, "TETRIS");
    display.setTextSize(1);
    textAt(10, 31, "4 BUTTON EDITION");
    textAt(19, 49, "DROP TO START");
  } else if (state == State::GAME_OVER) {
    display.drawRect(0, 0, 128, 64, SSD1306_WHITE);
    textAt(37, 7, "GAME OVER");
    display.drawFastHLine(8, 18, 112, SSD1306_WHITE);

    textAt(10, 25, "SCORE:");
    display.setCursor(52, 25);
    display.print(score);

    textAt(10, 37, "BEST:");
    display.setCursor(52, 37);
    display.print(bestScore);

    textAt(19, 52, "DROP TO RETRY");
  } else {
    drawGame();
  }

  display.display();
}

void setup() {
  Serial.begin(115200);

  leftButton.begin();
  rightButton.begin();
  turnButton.begin();
  dropButton.begin();

  Wire.begin(SDA_PIN, SCL_PIN);

  // Verify that something responds at the configured address.
  Wire.beginTransmission(OLED_ADDRESS);
  if (Wire.endTransmission() != 0) {
    Serial.println("OLED not found. Check wiring/address (0x3C/0x3D).");
    while (true)
      delay(1000);
  }

  // false keeps our explicitly configured Wire pins.
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS, true, false)) {
    Serial.println("OLED framebuffer allocation failed.");
    while (true)
      delay(1000);
  }

  render();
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
    // Requires a fresh press after a short game-over guard.
    if (uint32_t(now - gameOverTime) >= 500 && dropButton.pressed) {
      startGame();
    }
  } else {
    bool left = leftButton.action(now, true);
    bool right = rightButton.action(now, true);

    // Opposite buttons held together cancel movement.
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

  // Limit OLED transfers to about 30 frames per second.
  if (uint32_t(now - lastFrame) >= 33) {
    lastFrame = now;
    render();
  }

  delay(1);
}
