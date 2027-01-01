#include <Arduino.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include "Board.h"
#include "Launcher.h"
#include "MicNetwork.h"
#include "Screen.h"
#include "Settings.h"
#include "Sound.h"
#include "Ui.h"

namespace {
constexpr uint32_t FrameMs = 20;
constexpr uint32_t HomeHoldMs = 700;
constexpr uint32_t HomeHintMs = 200; // pause and show progress after this long
constexpr uint32_t DimAfterMs = 30000;

Buttons buttons;
Launcher launcher;
Screen screen;
const App *activeApp = nullptr;
const char *resetReason = nullptr;
const char *resetStage = nullptr;
bool waitForRelease = false;
bool homeHeld = false, homeHint = false;
uint32_t homeHeldSince = 0;
bool redraw = true;
bool asleep = false;
uint32_t lastFrame = 0;
uint32_t lastActivity = 0;

void drawReset() {
  Ui::centered(screen, 5, "MicStream");
  Ui::centered(screen, 18, "Restarted");
  screen.drawFastHLine(2, 31, 60, SSD1306_WHITE);
  Ui::centered(screen, 40, resetReason);
  Ui::centered(screen, 63, "Last stage");
  Ui::centered(screen, 76, resetStage);
  Ui::prompt(screen, "MENU");
}

void drawHomeHint(uint32_t now) {
  Ui::panel(screen);
  Ui::centered(screen, 50, "MENU");
  const uint32_t held = min(now - homeHeldSince, HomeHoldMs);
  screen.drawRect(8, 68, 48, 6, SSD1306_WHITE);
  screen.fillRect(8, 68, 48 * held / HomeHoldMs, 6, SSD1306_WHITE);
}

void render(uint32_t now) {
  screen.clearDisplay();
  screen.setTextSize(1);
  screen.setTextColor(SSD1306_WHITE);
  screen.setTextWrap(false);
  if (resetReason)
    drawReset();
  else if (activeApp)
    activeApp->draw(screen);
  else
    launcher.draw(screen);
  if (homeHint)
    drawHomeHint(now);
  screen.present();
}

// Holding both left buttons leaves any app. Returns true once it completes.
bool homeRequested(uint32_t now) {
  if (!buttons[ButtonId::LeftUp].held || !buttons[ButtonId::LeftDown].held) {
    redraw |= homeHint; // remove the progress bar
    homeHeld = homeHint = false;
    return false;
  }
  if (!homeHeld) {
    homeHeld = true;
    homeHeldSince = now;
  }
  if (!homeHint && now - homeHeldSince >= HomeHintMs) {
    homeHint = true;
    if (activeApp->pause) {
      activeApp->pause();
      Sound::play(Sound::Pause);
    }
  }
  return now - homeHeldSince >= HomeHoldMs;
}

void update(uint32_t now) {
  if (waitForRelease) {
    waitForRelease = buttons.anyHeld();
    return;
  }
  if (resetReason) {
    if (buttons[ButtonId::RightDown].pressed) {
      resetReason = nullptr;
      Sound::play(Sound::Select);
      waitForRelease = redraw = true;
    }
    return;
  }
  if (!activeApp) {
    activeApp = launcher.update(buttons, now);
    if (activeApp) {
      // Starting a radio takes a while, which would hold a note until it ends.
      Sound::stop();
      activeApp->open();
      Sound::play(Sound::Open);
      waitForRelease = redraw = true;
    }
    return;
  }
  if (homeRequested(now)) {
    homeHeld = homeHint = false;
    Sound::stop();
    if (activeApp->close)
      activeApp->close();
    Sound::play(Sound::Back);
    activeApp = nullptr;
    waitForRelease = redraw = true;
    return;
  }
  activeApp->update(buttons, now);
}

// Light sleep keeps RAM, so a paused game is still there afterward.
void nap() {
  if (btStarted()) { // the radio must not be stopped underneath its driver
    delay(20);
    return;
  }
  for (uint8_t pin : Board::ButtonPins)
    gpio_wakeup_enable(static_cast<gpio_num_t>(pin), GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  Serial.flush();
  if (esp_light_sleep_start() != ESP_OK)
    delay(20);
  for (uint8_t pin : Board::ButtonPins)
    gpio_wakeup_disable(static_cast<gpio_num_t>(pin));
}

// Dims, then sleeps, when nobody is using the board. Returns true if asleep.
bool idle(uint32_t now) {
  const bool touched = buttons.anyHeld();
  if (asleep) {
    if (!touched) {
      nap();
      return true;
    }
    asleep = false;
    waitForRelease = redraw = true; // the waking press does nothing else
    screen.setPower(true);
  }
  if (touched || (activeApp && activeApp->keepAwake && activeApp->keepAwake()))
    lastActivity = now;

  const uint32_t quiet = now - lastActivity;
  const uint32_t limit = Settings::sleepAfterMs();
  if (limit && quiet >= limit) {
    if (activeApp && activeApp->pause)
      activeApp->pause();
    // The pin goes low when the current wave ends. Light sleep would freeze it
    // before that, leaving the buzzer powered. Waves last 10 ms at most.
    Sound::stop();
    delay(10);
    screen.setPower(false);
    asleep = true;
    return true;
  }
  screen.setBrightness(quiet >= DimAfterMs ? 1 : Settings::contrast());
  return false;
}
}

void setup() {
  // Fast enough for every app and noticeably easier on the battery than 240.
  // MicStream's 80 MHz mode also uses the same PLL setting.
  setCpuFrequencyMhz(160);
  Serial.begin(115200);
  buttons.begin();
  Settings::load();
  Sound::begin();

  Wire.begin(Board::OledSda, Board::OledScl, Board::BusHz);
  while (true) {
    Wire.beginTransmission(Board::OledAddress);
    if (Wire.endTransmission() == 0)
      break;
    Serial.println(F("OLED not found. Check SDA, SCL and address 0x3C."));
    delay(1000);
  }
  if (!screen.start()) {
    Serial.println(F("OLED framebuffer allocation failed."));
    while (true)
      delay(1000);
  }

  resetReason = MicNetwork::takeReset(resetStage);
  if (resetReason)
    Serial.printf("MicStream reset: %s, last stage: %s\n", resetReason, resetStage);
  Serial.println(F("App launcher ready."));
  if (resetReason)
    Sound::play(Sound::Error);
  else
    Sound::play(Sound::Boot);
  lastActivity = millis();
}

void loop() {
  const uint32_t now = millis();
  buttons.poll(now);
  Sound::update(now);
  if (idle(now))
    return;
  update(now);

  if (screen.busy()) {
    screen.flushPage();
    return;
  }
  const bool changed = redraw || homeHint || !activeApp || !activeApp->needsRedraw ||
                       activeApp->needsRedraw();
  if (changed && now - lastFrame >= FrameMs) {
    lastFrame = now;
    redraw = false;
    render(now);
  } else {
    delay(1);
  }
}
