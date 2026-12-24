#include "Settings.h"
#include "App.h"
#include "Icons.h"
#include "Store.h"
#include "Ui.h"

namespace {
struct Option {
  const char *name, *key;
  uint8_t value; // starts at the default
  const char *labels[4];
};

Option options[] = {
    {"Bright", "bright", 2, {"Low", "Medium", "High", "Max"}},
    {"Sleep", "sleep", 1, {"1 min", "2 min", "5 min", "Never"}},
};
constexpr int count = sizeof(options) / sizeof(options[0]);
constexpr uint8_t contrasts[] = {1, 70, 207, 255};
constexpr uint32_t sleepMinutes[] = {1, 2, 5, 0};
int selected;

void open() { selected = 0; }

void update(const Buttons &buttons, uint32_t) {
  if (buttons[ButtonId::LeftUp].pressed || buttons[ButtonId::LeftDown].pressed)
    selected = (selected + 1) % count;
  if (buttons[ButtonId::RightDown].pressed) {
    Option &option = options[selected];
    option.value = (option.value + 1) % 4;
    Store::put(option.key, option.value);
  }
}

void draw(Adafruit_SSD1306 &d) {
  Ui::centered(d, 5, "SETTINGS");
  d.drawFastHLine(4, 17, 56, SSD1306_WHITE);
  for (int i = 0; i < count; ++i) {
    const int y = 21 + i * 32;
    if (i == selected)
      d.fillRoundRect(2, y, 60, 28, 3, SSD1306_WHITE);
    else
      d.drawRoundRect(2, y, 60, 28, 3, SSD1306_WHITE);
    d.setTextColor(i == selected ? SSD1306_BLACK : SSD1306_WHITE);
    Ui::centered(d, y + 5, options[i].name);
    Ui::centered(d, y + 16, options[i].labels[options[i].value]);
    d.setTextColor(SSD1306_WHITE);
  }
  Ui::centered(d, 87, "Hold left");
  Ui::centered(d, 98, "for menu");
  Ui::prompt(d, "D4 CHANGE");
}
}

namespace Settings {
void load() {
  for (Option &option : options)
    option.value = Store::get(option.key, option.value) % 4;
}
uint8_t contrast() { return contrasts[options[0].value]; }
uint32_t sleepAfterMs() { return sleepMinutes[options[1].value] * 60000; }
}

extern const App settingsApp = {"Settings", Icons::Settings, open, update, draw};
