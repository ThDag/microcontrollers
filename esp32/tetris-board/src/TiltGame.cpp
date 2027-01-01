#include "TiltGame.h"
#include "BoardGyro.h"
#include "Sound.h"
#include "Ui.h"

using Ui::centered;
using Ui::prompt;

// Old "turns" values were relative to an upright board. Do not apply a
// previously saved manual correction on top of the new mounting rotation.
static constexpr char RotationKey[] = "rightTurns";

void TiltGame::calibrate(uint32_t now) {
  sensor = BoardGyro::begin(true);
  lastPoll = lastSample = now;
  filter = {};
  tilt = {};
  rates = {};
  acceleration = {0, 0, 1};
}

void TiltGame::open() {
  records.begin("tilt-games");
  turns = records.getUChar(RotationKey, 0);
  const uint32_t now = millis();
  GameFlow::open(now);
  calibrate(now);
}

void TiltGame::close() {
  BoardGyro::stop();
  records.end();
}

TiltGame::Event TiltGame::update(const Buttons &buttons, uint32_t now) {
  const bool wasReady = filter.ready();
  if (sensor && now - lastPoll >= 6) {
    lastPoll = now;
    if (BoardGyro::read(rates, &acceleration)) {
      filter.sample(rates, acceleration, now - lastSample);
      lastSample = now;
    } else if (now - lastSample > 300) {
      sensor = false;
      filter = {};
      pause();
      Sound::play(Sound::Error, Sound::Important);
    }
  }
  tilt = filter.value(turns);
  if (!wasReady && filter.ready())
    Sound::play(Sound::Ready);

  const Screen before = screen;
  const Event event = GameFlow::update(buttons, now, filter.ready());
  Sound::screenChange(before, *this, event);
  if (before == Result && screen == Result && !sensor && !settling(now))
    screen = Title; // the title explains the sensor problem
  if (before == Title || before == Paused) {
    if (buttons[ButtonId::LeftDown].pressed && !buttons[ButtonId::LeftUp].held) {
      calibrate(now);
      Sound::play(Sound::Select);
    }
    if (rotates && buttons[ButtonId::LeftUp].pressed && !buttons[ButtonId::LeftDown].held) {
      turns = (turns + 1) % 4;
      Sound::play(Sound::Select);
    }
    if (screen == Playing && turns != records.getUChar(RotationKey, 0))
      records.putUChar(RotationKey, turns);
  }
  return event;
}

bool TiltGame::drawWaiting(Adafruit_SSD1306 &display, int y) const {
  if (filter.ready())
    return false;
  centered(display, y, sensor ? "HOLD STILL" : "IMU ERROR");
  if (sensor)
    centered(display, y + 12, "TO CENTER");
  else
    Ui::hint(display, y + 12, ButtonId::LeftDown, "RETRY");
  return true;
}

void TiltGame::drawControls(Adafruit_SSD1306 &display) const {
  if (screen == Paused)
    Ui::paused(display, 0);
  if (!drawWaiting(display, 64)) {
    display.drawRoundRect(1, 60, 25, 25, 4, SSD1306_WHITE);
    display.drawFastHLine(10, 72, 7, SSD1306_WHITE);
    display.drawFastVLine(13, 69, 7, SSD1306_WHITE);
    display.fillCircle(13 + lroundf(tilt.x * 9), 72 + lroundf(tilt.y * 9), 2,
                       SSD1306_WHITE);
    Ui::hintAt(display, 28, 62, ButtonId::LeftUp, "Turn");
    Ui::hintAt(display, 28, 76, ButtonId::LeftDown, "Zero");
  }
  if (screen == Title)
    Ui::menuHint(display, 103);
  if (filter.ready())
    prompt(display, screen == Paused ? "RESUME" : "START");
}
