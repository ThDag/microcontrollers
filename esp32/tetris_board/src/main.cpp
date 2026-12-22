#include <Arduino.h>
#include <Wire.h>
#include "Board.h"
#include "Launcher.h"

namespace {
Buttons buttons;
Launcher launcher;
Adafruit_SSD1306 display(Board::OledWidth, Board::OledHeight, &Wire, -1);
const App *activeApp = nullptr;
bool waitForRelease = false;
bool homeHeld = false;
uint32_t homeHeldSince = 0;
uint32_t lastFrame = 0;
constexpr uint32_t HomeHoldMs = 700;
constexpr uint32_t FrameIntervalMs = 33;

void render() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setTextWrap(false);
  if (activeApp)
    activeApp->draw(display);
  else
    launcher.draw(display);
  display.display();
}

bool homeRequested(uint32_t now) {
  const bool right = activeApp->homeOnRight;
  if (!buttons[right ? ButtonId::RightUp : ButtonId::LeftUp].held ||
      !buttons[right ? ButtonId::RightDown : ButtonId::LeftDown].held) {
    homeHeld = false;
    return false;
  }
  if (!homeHeld) {
    homeHeld = true;
    homeHeldSince = now;
  }
  return now - homeHeldSince >= HomeHoldMs;
}

void update(uint32_t now) {
  if (waitForRelease) {
    waitForRelease = buttons.anyHeld();
    return;
  }

  if (activeApp) {
    if (homeRequested(now)) {
      homeHeld = false;
      if (activeApp->close)
        activeApp->close();
      activeApp = nullptr;
      waitForRelease = true;
    } else {
      activeApp->update(buttons, now);
    }
    return;
  }

  activeApp = launcher.update(buttons);
  if (activeApp) {
    activeApp->open();
    waitForRelease = true;
  }
}
}

void setup() {
  Serial.begin(115200);
  buttons.begin();

  Wire.begin(Board::OledSda, Board::OledScl);
  Wire.beginTransmission(Board::OledAddress);
  if (Wire.endTransmission() != 0) {
    Serial.println(F("OLED not found. Check SDA, SCL and address 0x3C."));
    while (true)
      delay(1000);
  }

  if (!display.begin(SSD1306_SWITCHCAPVCC, Board::OledAddress, true, false)) {
    Serial.println(F("OLED framebuffer allocation failed."));
    while (true)
      delay(1000);
  }

  display.setRotation(Board::OledRotation);
  render();
  Serial.println(F("App launcher ready."));
}

void loop() {
  const uint32_t now = millis();
  buttons.poll(now);
  update(now);

  if (now - lastFrame >= FrameIntervalMs &&
      (!activeApp || !activeApp->needsRedraw || activeApp->needsRedraw())) {
    lastFrame = now;
    render();
  }
  delay(1);
}
