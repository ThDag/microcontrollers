#include "Launcher.h"

extern const App tetrisApp;
extern const App buttonTestApp;
extern const App snakeApp;
extern const App mouseApp;

namespace {
const App *const apps[] = {&tetrisApp, &snakeApp, &buttonTestApp, &mouseApp};
constexpr size_t appCount = sizeof(apps) / sizeof(apps[0]);
constexpr size_t visibleRows = 4;
}

const App *Launcher::update(const Buttons &buttons) {
  const ButtonInput &up = buttons[ButtonId::LeftUp];
  const ButtonInput &down = buttons[ButtonId::LeftDown];
  if (up.action() && !down.held)
    selected = (selected + appCount - 1) % appCount;
  if (down.action() && !up.held)
    selected = (selected + 1) % appCount;
  if (buttons[ButtonId::RightDown].pressed)
    return apps[selected];
  return nullptr;
}

void Launcher::draw(Adafruit_SSD1306 &display) const {
  display.setTextSize(2);
  display.setCursor(8, 7);
  display.print(F("APPS"));
  display.drawFastHLine(4, 26, 56, SSD1306_WHITE);

  display.setTextSize(1);
  const size_t first = selected / visibleRows * visibleRows;
  for (size_t row = 0; row < visibleRows && first + row < appCount; ++row) {
    const size_t index = first + row;
    const int y = 29 + static_cast<int>(row) * 18;
    const bool highlighted = index == selected;
    if (highlighted)
      display.fillRect(3, y, 58, 17, SSD1306_WHITE);
    display.setTextColor(highlighted ? SSD1306_BLACK : SSD1306_WHITE);
    display.setCursor(8, y + 5);
    display.print(apps[index]->name);
  }

  display.setTextColor(SSD1306_WHITE);
  display.drawFastHLine(4, 101, 56, SSD1306_WHITE);
  display.setCursor(5, 107);
  display.print(F("D6/D8 NAV"));
  display.setCursor(5, 118);
  display.print(F("D4 OPEN"));
}
