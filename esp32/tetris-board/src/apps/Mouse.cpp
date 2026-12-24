#include "App.h"
#include "BluetoothMouse.h"
#include "BoardGyro.h"
#include "Icons.h"

namespace {
constexpr float speeds[] = {0.6f, 1.0f, 1.6f};
constexpr const char *speedNames[] = {"SLOW", "MED", "FAST"};
// Show physical sensor axes for the four controller-frame pitch modes.
constexpr const char *pitchNames[] = {"-Y", "+X", "+Y", "-X"};
uint8_t speed = 1, orientation = 0;
MouseMotion motion;
bool gyroOk, connected, dirty, paused;
uint32_t lastPoll, lastSample, controlStart;
bool controlUp, bothRight;

void calibrate(uint32_t now) {
  motion = {};
  gyroOk = BoardGyro::begin();
  lastSample = lastPoll = now;
  dirty = true;
}

void open() {
  BluetoothMouse::open();
  paused = connected = false;
  calibrate(millis());
}

void close() {
  BluetoothMouse::close();
  BoardGyro::stop();
}

void controls(const Buttons &buttons, uint32_t now) {
  const bool up = buttons[ButtonId::RightUp].held;
  const bool down = buttons[ButtonId::RightDown].held;
  if (!paused && (up || down)) {
    paused = true;
    controlUp = up;
    bothRight = false;
    controlStart = now;
    motion.pause();
    dirty = true;
  }
  if (up && down)
    bothRight = true;
  if (paused && !up && !down) {
    paused = false;
    dirty = true;
    // Apply taps on release so holding both right buttons can exit cleanly.
    if (bothRight)
      return;
    if (controlUp) {
      if (now - controlStart >= 700)
        orientation = (orientation + 1) % 4;
      else
        speed = (speed + 1) % 3;
    } else if (now - controlStart < 700) {
      calibrate(now);
    }
  }
}

MouseDelta sample(uint32_t now) {
  if (!gyroOk || now - lastPoll < 5)
    return {};
  lastPoll = now;
  GyroRates rates;
  if (!BoardGyro::read(rates)) {
    if (now - lastSample > 250) {
      gyroOk = false;
      dirty = true;
    }
    return {};
  }
  const uint32_t elapsed = now - lastSample;
  lastSample = now;

  if (!motion.ready()) {
    const unsigned previous = motion.progress();
    motion.calibrate(rates);
    // Limit OLED transfers while collecting samples on the same I2C bus.
    constexpr unsigned step = MouseMotion::CalibrationSamples / 8;
    if (previous / step != motion.progress() / step)
      dirty = true;
    return {};
  }
  if (paused || !connected)
    return {};
  return motion.move(rates, elapsed, speeds[speed], orientation);
}

void update(const Buttons &buttons, uint32_t now) {
  const bool ready = BluetoothMouse::ready();
  if (ready != connected) {
    connected = ready;
    motion.pause();
    dirty = true;
  }

  controls(buttons, now);
  const MouseDelta delta = sample(now);
  if (connected) {
    const uint8_t mask = (buttons[ButtonId::LeftUp].held ? 1 : 0) |
                         (buttons[ButtonId::LeftDown].held ? 2 : 0);
    BluetoothMouse::send(mask, delta);
  }
}

bool needsRedraw() { return dirty; }
bool keepAwake() { return true; }

void draw(Adafruit_SSD1306 &display) {
  dirty = false;
  display.setCursor(5, 4);
  display.print(BluetoothMouse::Name);
  display.drawFastHLine(3, 16, 58, SSD1306_WHITE);
  display.setCursor(5, 22);
  display.print(connected ? F("Connected") : F("Pair BLE"));
  display.setCursor(2, 36);
  if (!gyroOk) {
    display.print(F("Gyro error"));
  } else if (paused) {
    display.print(F("  Paused"));
  } else if (!motion.ready()) {
    display.print(F("Hold still"));
    display.drawRect(4, 48, 56, 6, SSD1306_WHITE);
    display.fillRect(5, 49, 54 * motion.progress() / MouseMotion::CalibrationSamples,
                     4, SSD1306_WHITE);
  } else {
    display.print(F("Pitch "));
    display.print(pitchNames[orientation]);
  }
  display.setCursor(5, 60);
  display.print(F("D6 Left"));
  display.setCursor(5, 71);
  display.print(F("D8 Right"));
  display.setCursor(5, 82);
  display.print(F("D1 "));
  display.print(speedNames[speed]);
  display.setCursor(5, 93);
  display.print(gyroOk ? F("D4 Recal") : F("D4 Retry"));
  display.drawFastHLine(3, 104, 58, SSD1306_WHITE);
  display.setCursor(2, 109);
  display.print(F("Hold right"));
  display.setCursor(5, 119);
  display.print(F("for apps"));
}
}

extern const App mouseApp = {"Mouse", Icons::Mouse, open, update, draw,
                             close, nullptr, needsRedraw, keepAwake, true};
