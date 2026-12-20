#include "App.h"

namespace {
constexpr int Columns = 12;
constexpr int Rows = 20;
constexpr int Capacity = Columns * Rows;
constexpr int Cell = 5;
constexpr int FieldX = 2;
constexpr int FieldY = 24;
constexpr uint32_t StartDelay = 500;
constexpr uint32_t FastestStep = 75;
constexpr uint32_t StartingStep = 230;

struct Point {
  int8_t x;
  int8_t y;

  bool operator==(Point other) const { return x == other.x && y == other.y; }
};

enum class State { Ready, Playing, GameOver, Won };

struct DirectionButton {
  ButtonId button;
  Point direction;
};

constexpr DirectionButton controls[] = {
    {ButtonId::LeftUp, {-1, 0}},
    {ButtonId::LeftDown, {0, 1}},
    {ButtonId::RightUp, {0, -1}},
    {ButtonId::RightDown, {1, 0}},
};

State state;
Point body[Capacity];
Point food;
Point direction;
Point nextDirection;
int length;
int score;
uint32_t lastStep;
uint32_t endedAt;
uint32_t stepInterval;

bool occupies(Point position, int segments) {
  for (int i = 0; i < segments; ++i) {
    if (body[i] == position)
      return true;
  }
  return false;
}

void placeFood() {
  long emptyIndex = random(Capacity - length);
  for (int8_t y = 0; y < Rows; ++y) {
    for (int8_t x = 0; x < Columns; ++x) {
      const Point position{x, y};
      if (!occupies(position, length) && emptyIndex-- == 0) {
        food = position;
        return;
      }
    }
  }
}

void start(uint32_t now) {
  length = 3;
  score = 0;
  for (int8_t i = 0; i < length; ++i)
    body[i] = {static_cast<int8_t>(Columns / 2 - i), Rows / 2};

  direction = {1, 0};
  nextDirection = direction;
  randomSeed(micros());
  placeFood();
  lastStep = now;
  stepInterval = StartingStep;
  state = State::Playing;
}

void move(uint32_t now) {
  direction = nextDirection;
  const Point head{
      static_cast<int8_t>(body[0].x + direction.x),
      static_cast<int8_t>(body[0].y + direction.y)};
  const bool eats = head == food;

  // Only test the tail for collision if it will stay on this step.
  if (head.x < 0 || head.x >= Columns || head.y < 0 || head.y >= Rows ||
      occupies(head, eats ? length : length - 1)) {
    state = State::GameOver;
    endedAt = now;
    return;
  }

  if (eats)
    ++length;
  for (int i = length - 1; i > 0; --i)
    body[i] = body[i - 1];
  body[0] = head;

  if (!eats)
    return;

  ++score;
  if (length == Capacity) {
    state = State::Won;
    endedAt = now;
    return;
  }

  if (stepInterval > FastestStep)
    stepInterval -= 5;
  placeFood();
}

void open() { state = State::Ready; }

void update(const Buttons &buttons, uint32_t now) {
  if (state != State::Playing) {
    const bool canStart = state == State::Ready || now - endedAt >= StartDelay;
    if (canStart && buttons[ButtonId::RightDown].pressed)
      start(now);
    return;
  }

  // Accept one perpendicular turn per step to prevent a double turn reversing.
  if (nextDirection == direction) {
    for (const DirectionButton &control : controls) {
      if (buttons[control.button].pressed &&
          (control.direction.x != 0) != (direction.x != 0)) {
        nextDirection = control.direction;
        break;
      }
    }
  }

  if (now - lastStep >= stepInterval) {
    lastStep = now;
    move(now);
  }
}

void label(Adafruit_SSD1306 &display, int x, int y,
           const __FlashStringHelper *text) {
  display.setCursor(x, y);
  display.print(text);
}

void draw(Adafruit_SSD1306 &display) {
  if (state == State::Ready) {
    display.setTextSize(2);
    label(display, 2, 9, F("SNAKE"));
    display.setTextSize(1);
    display.drawFastHLine(4, 31, 56, SSD1306_WHITE);
    label(display, 5, 47, F("D6<   D1^"));
    label(display, 5, 61, F("D8v   D4>"));
    label(display, 8, 93, F("D4 START"));
    return;
  }

  if (state != State::Playing) {
    label(display, 5, 24, state == State::Won ? F("YOU WIN") : F("GAME OVER"));
    label(display, 5, 49, F("SCORE "));
    display.print(score);
    label(display, 5, 85, F("D4 RETRY"));
    return;
  }

  label(display, 2, 7, F("SCORE "));
  display.print(score);
  display.drawRect(FieldX - 1, FieldY - 1, Columns * Cell + 2,
                   Rows * Cell + 2, SSD1306_WHITE);

  for (int i = 0; i < length; ++i) {
    display.fillRect(FieldX + body[i].x * Cell, FieldY + body[i].y * Cell,
                     Cell - 1, Cell - 1, SSD1306_WHITE);
  }
  display.drawCircle(FieldX + food.x * Cell + 2, FieldY + food.y * Cell + 2,
                     1, SSD1306_WHITE);
}
}

extern const App snakeApp = {"Snake", open, update, draw};
