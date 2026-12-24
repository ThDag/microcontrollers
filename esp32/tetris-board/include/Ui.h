#pragma once

#include <Adafruit_SSD1306.h>
#include "Buttons.h"

// Shared drawing helpers for the upright 64 x 128 screen.
namespace Ui {
constexpr int Width = 64, Height = 128;

void centered(Adafruit_SSD1306 &display, int y, const char *text, int size = 1);
void centered(Adafruit_SSD1306 &display, int y, uint32_t value, int size = 1);
// The screen never names pins. A 9 x 9 picture of the four buttons, with the
// ones to press lit, stands for a button. `buttons` has one bit per ButtonId.
constexpr uint8_t only(ButtonId id) { return 1 << static_cast<uint8_t>(id); }
void pad(Adafruit_SSD1306 &display, int x, int y, uint8_t buttons,
         uint16_t color = SSD1306_WHITE);
// A button and what it does, centered or starting at x. Up to 8 characters.
void hint(Adafruit_SSD1306 &display, int y, ButtonId id, const char *text);
void hintAt(Adafruit_SSD1306 &display, int x, int y, ButtonId id, const char *text);
// Highlighted main action at the bottom of the screen, on the lower right button.
void prompt(Adafruit_SSD1306 &display, const char *text);
// 3 x 5 pixel capitals, for labels that would not fit otherwise.
void tiny(Adafruit_SSD1306 &display, int x, int y, const char *text);
// Draws text art, where '#' is lit and 'o' is cleared.
void sprite(Adafruit_SSD1306 &display, int x, int y, int width, const char *art,
            int scale = 1);
// Four labels of up to five characters, laid out like the physical buttons.
void buttonMap(Adafruit_SSD1306 &display, int y, const char *leftUp,
               const char *rightUp, const char *leftDown, const char *rightDown);
// Cleared, outlined box over the middle of a game.
void panel(Adafruit_SSD1306 &display, int y = 38);
// The same pause menu in every game, 50 pixels tall.
void paused(Adafruit_SSD1306 &display, int y = 38);
// "BEST" and a record on one line, or just the number if it is long.
void best(Adafruit_SSD1306 &display, int y, uint32_t value);
// Underlined heading for apps that are not games.
void title(Adafruit_SSD1306 &display, const char *text);
// Reminder of the shortcut that leaves every app, 5 pixels tall.
void menuHint(Adafruit_SSD1306 &display, int y);
}
