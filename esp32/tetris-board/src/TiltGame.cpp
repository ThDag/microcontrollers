#include "TiltGame.h"
#include "BoardGyro.h"

// Old "turns" values were relative to an upright board. Do not apply a
// previously saved manual correction on top of the new mounting rotation.
static constexpr char RotationKey[] = "rightTurns";

void TiltGame::calibrate(uint32_t now) {
  sensor = BoardGyro::begin(true);
  lastPoll = lastSample = now;
  filter = {};
  tilt = {};
}

void TiltGame::open() {
  records.begin("tilt-games");
  turns = records.getUChar(RotationKey, 0);
  screen = Title;
  lastUpdate = millis();
  calibrate(lastUpdate);
}

void TiltGame::close() {
  BoardGyro::stop();
  records.end();
}

void TiltGame::finish(uint32_t now) {
  screen = Result;
  finishedAt = now;
}

TiltGame::Event TiltGame::update(const Buttons &buttons, uint32_t now) {
  elapsedMs = now - lastUpdate;
  if (elapsedMs > 64)
    elapsedMs = 64;
  lastUpdate = now;
  if (sensor && now - lastPoll >= 6) {
    lastPoll = now;
    GyroRates rates;
    Acceleration acceleration;
    if (BoardGyro::read(rates, &acceleration)) {
      filter.sample(rates, acceleration, now - lastSample);
      lastSample = now;
    } else if (now - lastSample > 300) {
      sensor = false;
      filter = {};
      if (screen == Playing)
        screen = Paused;
    }
  }
  tilt = filter.value(turns);

  const bool d1 = buttons[ButtonId::RightUp].pressed;
  const bool d4 = buttons[ButtonId::RightDown].pressed;
  if (screen == Playing) {
    if (d1)
      screen = Paused;
    return None;
  }
  if (screen == Result && now - finishedAt < 450)
    return None;
  if (screen == Result && !sensor)
    screen = Title;
  if (screen != Result) {
    if (buttons[ButtonId::LeftDown].pressed && !buttons[ButtonId::LeftUp].held)
      calibrate(now);
    if (buttons[ButtonId::LeftUp].pressed && !buttons[ButtonId::LeftDown].held)
      turns = (turns + 1) % 4;
    if (d1 && screen == Title)
      return Select;
  }
  if (!filter.ready())
    return None;
  if (d4 || (d1 && (screen == Paused || screen == Result))) {
    if (turns != records.getUChar(RotationKey, 0))
      records.putUChar(RotationKey, turns);
    const bool resume = screen == Paused && d4;
    screen = Playing;
    elapsedMs = 0;
    return resume ? None : Start;
  }
  return None;
}

void centered(Adafruit_SSD1306 &display, int y, const char *text, int size) {
  display.setTextSize(size);
  display.setCursor((64 - static_cast<int>(strlen(text)) * 6 * size + size) / 2, y);
  display.print(text);
  display.setTextSize(1);
}

void prompt(Adafruit_SSD1306 &display, const char *text) {
  display.fillRoundRect(1, 111, 62, 16, 3, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  centered(display, 115, text);
  display.setTextColor(SSD1306_WHITE);
}

void TiltGame::drawControls(Adafruit_SSD1306 &display, const char *option) const {
  if (screen == Paused) {
    centered(display, 6, "PAUSE", 2);
    centered(display, 29, "D1 restart");
    centered(display, 44, option);
  }
  if (filter.ready()) {
    display.drawRoundRect(1, 60, 25, 25, 4, SSD1306_WHITE);
    display.drawFastHLine(10, 72, 7, SSD1306_WHITE);
    display.drawFastVLine(13, 69, 7, SSD1306_WHITE);
    display.fillCircle(13 + lroundf(tilt.x * 9), 72 + lroundf(tilt.y * 9), 2,
                       SSD1306_WHITE);
    display.setCursor(28, 62);
    display.print(F("D6 ROT"));
    display.setCursor(28, 76);
    display.print(F("D8 CTR"));
  } else {
    centered(display, 64, sensor ? "HOLD STILL" : "IMU ERROR");
    centered(display, 76, sensor ? "TO CENTER" : "D8 RETRY");
  }
  if (screen == Paused) {
    centered(display, 89, "Hold left");
    centered(display, 99, "for menu");
  } else {
    centered(display, 94, option);
  }
  if (filter.ready())
    prompt(display, screen == Paused ? "D4 RESUME" : "D4 START");
}
