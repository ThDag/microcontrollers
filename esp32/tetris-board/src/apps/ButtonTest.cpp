#include "App.h"
#include "Icons.h"

namespace {
bool held[4] = {};
constexpr ButtonId positions[] = {
    ButtonId::LeftUp, ButtonId::RightUp, ButtonId::LeftDown, ButtonId::RightDown};

void open() {
  for (bool &value : held)
    value = false;
}

void update(const Buttons &buttons, uint32_t) {
  for (size_t i = 0; i < 4; ++i)
    held[i] = buttons[positions[i]].held;
}

void drawButton(Adafruit_SSD1306 &display, int x, int y, const char *label,
                bool pressed) {
  if (pressed)
    display.fillRect(x, y, 23, 22, SSD1306_WHITE);
  else
    display.drawRect(x, y, 23, 22, SSD1306_WHITE);
  display.setTextColor(pressed ? SSD1306_BLACK : SSD1306_WHITE);
  display.setCursor(x + 6, y + 7);
  display.print(label);
}

void draw(Adafruit_SSD1306 &display) {
  display.setCursor(8, 10);
  display.print(F("BUTTONS"));
  display.drawFastHLine(4, 25, 56, SSD1306_WHITE);
  drawButton(display, 5, 35, "D6", held[0]);
  drawButton(display, 36, 35, "D1", held[1]);
  drawButton(display, 5, 64, "D8", held[2]);
  drawButton(display, 36, 64, "D4", held[3]);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(5, 103);
  display.print(F("HOLD LEFT"));
  display.setCursor(5, 115);
  display.print(F("FOR APPS"));
}
}

extern const App buttonTestApp = {"Buttons", Icons::Buttons, open, update, draw};
