#include "App.h"
#include "Icons.h"
#include "Sound.h"
#include "Ui.h"

namespace {
bool held[4] = {};
constexpr ButtonId positions[] = {
    ButtonId::LeftUp, ButtonId::RightUp, ButtonId::LeftDown, ButtonId::RightDown};
constexpr uint16_t notes[] = {1047, 1568, 2093, 2637}; // Hz, same order
uint16_t playing;

void open() {
  for (bool &value : held)
    value = false;
  playing = 0;
}

void update(const Buttons &buttons, uint32_t) {
  uint16_t note = 0;
  for (size_t i = 0; i < 4; ++i) {
    held[i] = buttons[positions[i]].held;
    if (held[i])
      note = notes[i];
  }
  // Both left buttons are the menu shortcut, so they stay quiet.
  if (held[0] && held[2])
    note = 0;
  if (note == playing)
    return;
  playing = note;
  if (note)
    Sound::tone(note, 60000, Sound::Important); // until let go
  else
    Sound::stop();
}

// Laid out like the real buttons. Each one fills in and sounds while it is held.
void draw(Adafruit_SSD1306 &display) {
  Ui::title(display, "Buttons");
  for (int i = 0; i < 4; ++i) {
    const int x = 4 + i % 2 * 31, y = 30 + i / 2 * 34;
    display.drawRoundRect(x, y, 25, 25, 5, SSD1306_WHITE);
    display.drawCircle(x + 12, y + 12, 8, SSD1306_WHITE);
    if (held[i])
      display.fillRoundRect(x, y, 25, 25, 5, SSD1306_WHITE);
  }
  Ui::menuHint(display, 110);
}
}

extern const App buttonTestApp = {"Buttons", Icons::Buttons, open, update, draw};
