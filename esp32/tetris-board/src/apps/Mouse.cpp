#include "App.h"
#include "BluetoothMouse.h"
#include "BoardGyro.h"
#include "Icons.h"
#include "Sound.h"
#include "Ui.h"

namespace {
constexpr float speeds[] = {0.6f, 1.0f, 1.6f};
constexpr const char *speedNames[] = {"SLOW", "MED", "FAST"};
// Show physical sensor axes for the four controller-frame pitch modes.
constexpr const char *pitchNames[] = {"-Y", "+X", "+Y", "-X"};
uint8_t speed = 1, orientation = 0;
MouseMotion motion;
bool gyroOk, linked, connected, dirty, paused;
uint32_t lastPoll, lastSample, controlStart;
bool controlUp, bothLeft;

void calibrate(uint32_t now) {
  motion = {};
  gyroOk = BoardGyro::begin();
  lastSample = lastPoll = now;
  dirty = true;
}

void open() {
  BluetoothMouse::open();
  paused = linked = connected = false;
  calibrate(millis());
}

void close() {
  BluetoothMouse::close();
  BoardGyro::stop();
}

void controls(const Buttons &buttons, uint32_t now) {
  const bool up = buttons[ButtonId::LeftUp].held;
  const bool down = buttons[ButtonId::LeftDown].held;
  if (!paused && (up || down)) {
    paused = true;
    controlUp = up;
    bothLeft = false;
    controlStart = now;
    motion.pause();
    dirty = true;
  }
  if (up && down)
    bothLeft = true;
  if (paused && !up && !down) {
    paused = false;
    dirty = true;
    // Apply taps on release so holding both left buttons can exit cleanly.
    if (bothLeft)
      return;
    if (controlUp) {
      if (now - controlStart >= 700)
        orientation = (orientation + 1) % 4;
      else
        speed = (speed + 1) % 3;
      Sound::play(Sound::Select);
    } else if (now - controlStart < 700) {
      calibrate(now);
      Sound::play(Sound::Select);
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
      Sound::play(Sound::Error, Sound::Important);
    }
    return {};
  }
  const uint32_t elapsed = now - lastSample;
  lastSample = now;

  if (!motion.ready()) {
    const unsigned previous = motion.progress();
    motion.calibrate(rates);
    if (motion.ready())
      Sound::play(Sound::Ready);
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
    if (connected)
      Sound::play(Sound::Start);
    else
      Sound::play(Sound::Back);
  }

  if (BluetoothMouse::linked() != linked) {
    linked = !linked;
    dirty = true;
  }

  controls(buttons, now);
  const MouseDelta delta = sample(now);
  if (connected) {
    const uint8_t mask = (buttons[ButtonId::RightUp].held ? 1 : 0) |
                         (buttons[ButtonId::RightDown].held ? 2 : 0);
    BluetoothMouse::send(mask, delta);
  }
}

bool needsRedraw() { return dirty; }
bool keepAwake() { return true; }

void draw(Adafruit_SSD1306 &display) {
  dirty = false;
  Ui::title(display, BluetoothMouse::Name);
  Ui::centered(display, 19, connected ? "Connected" : linked ? "Securing" : "Pair BLE");
  display.setCursor(5, 32);
  if (!gyroOk) {
    display.print(F("Gyro error"));
  } else if (paused) {
    display.print(F(" Paused"));
  } else if (!motion.ready()) {
    display.print(F("Hold still"));
    display.drawRect(4, 43, 56, 6, SSD1306_WHITE);
    display.fillRect(5, 44, 54 * motion.progress() / MouseMotion::CalibrationSamples,
                     4, SSD1306_WHITE);
  } else {
    display.print(F("Pitch "));
    display.print(pitchNames[orientation]);
  }
  Ui::buttonMap(display, 56, speedNames[speed], "CLICK", gyroOk ? "RECAL" : "RETRY", "RIGHT");
  Ui::pad(display, 1, 90, Ui::only(ButtonId::LeftUp));
  Ui::tiny(display, 13, 92, "HOLD: PITCH");
  Ui::pad(display, 1, 100, Ui::only(ButtonId::LeftDown));
  Ui::tiny(display, 13, 102, "HOLD: MOVE");
  display.drawFastHLine(2, 114, 60, SSD1306_WHITE);
  Ui::menuHint(display, 119);
}
}

extern const App mouseApp = {"Mouse", Icons::Mouse, open, update, draw,
                             close, nullptr, needsRedraw, keepAwake};
