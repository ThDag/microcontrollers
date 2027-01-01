#include "Launcher.h"
#include "Sound.h"
#include "Ui.h"

extern const App freefallApp;
extern const App tetrisApp;
extern const App snakeApp;
extern const App lighthouseApp;
extern const App panicApp;
extern const App gravityMazeApp;
extern const App synthApp;
extern const App mouseApp;
extern const App micStreamApp;
extern const App buttonTestApp;
extern const App settingsApp;

namespace {
const App *const apps[] = {&freefallApp,    &lighthouseApp, &panicApp, &tetrisApp,
                           &snakeApp,       &gravityMazeApp, &synthApp, &mouseApp,
                           &micStreamApp,   &buttonTestApp, &settingsApp};
constexpr int appCount = sizeof(apps) / sizeof(apps[0]);
constexpr uint32_t SlideMs = 130;
constexpr int Middle = 50, Spacing = 46;

const App &at(int index) { return *apps[(index + appCount) % appCount]; }
}

void Launcher::select(int step, uint32_t now) {
  selected = (selected + step + appCount) % appCount;
  direction = step;
  movedAt = now;
  Sound::play(Sound::Select);
}

const App *Launcher::update(const Buttons &buttons, uint32_t now) {
  const ButtonInput &up = buttons[ButtonId::LeftUp];
  const ButtonInput &down = buttons[ButtonId::LeftDown];
  // While a button is held, wait for each slide to finish.
  const bool settled = now - movedAt >= SlideMs + 40;
  if (!down.held && (up.pressed || (up.repeated && settled)))
    select(-1, now);
  else if (!up.held && (down.pressed || (down.repeated && settled)))
    select(1, now);
  return buttons[ButtonId::RightDown].pressed ? apps[selected] : nullptr;
}

void Launcher::draw(Adafruit_SSD1306 &display) const {
  const uint32_t elapsed = millis() - movedAt;
  const float left = elapsed < SlideMs ? 1 - float(elapsed) / SlideMs : 0;
  const int slide = lroundf(direction * left * left * Spacing);
  for (int i = -2; i <= 2; ++i) {
    const int y = Middle + i * Spacing + slide;
    const int scale = abs(y - Middle) < Spacing / 2 ? 2 : 1;
    if (y > -8 && y < 112)
      Ui::sprite(display, 32 - 8 * scale, y - 8 * scale, 16, at(selected + i).icon, scale);
  }

  display.fillRect(0, 70, 64, 15, SSD1306_BLACK);
  const int margin = strlen(at(selected).name) > 9 ? 0 : 2;
  display.fillRoundRect(margin, 71, 64 - 2 * margin, 13, 3, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  Ui::centered(display, 74, at(selected).name);
  display.setTextColor(SSD1306_WHITE);

  // Hints sit beside the buttons they describe.
  display.fillTriangle(1, 35, 7, 35, 4, 31, SSD1306_WHITE);
  display.fillTriangle(1, 95, 7, 95, 4, 99, SSD1306_WHITE);
  Ui::tiny(display, 48, 95, "OPEN");

  constexpr int pitch = 62 / appCount < 7 ? 62 / appCount : 7;
  for (int i = 0; i < appCount; ++i) {
    const int x = 32 - appCount * pitch / 2 + i * pitch + pitch / 2 - 1;
    if (i == selected)
      display.fillRect(x - 1, 121, 5, 5, SSD1306_WHITE);
    else
      display.fillRect(x, 122, 2, 2, SSD1306_WHITE);
  }
}
