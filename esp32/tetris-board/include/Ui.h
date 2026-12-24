#pragma once

#include <Adafruit_SSD1306.h>

// Shared drawing helpers for the upright 64 x 128 screen.
namespace Ui {
constexpr int Width = 64, Height = 128;

void centered(Adafruit_SSD1306 &display, int y, const char *text, int size = 1);
void centered(Adafruit_SSD1306 &display, int y, uint32_t value, int size = 1);
// Highlighted action at the bottom of the screen.
void prompt(Adafruit_SSD1306 &display, const char *text);
// 3 x 5 pixel capitals, for labels that would not fit otherwise.
void tiny(Adafruit_SSD1306 &display, int x, int y, const char *text);
void icon(Adafruit_SSD1306 &display, int x, int y, const char *art, int scale = 1);
// Four labels of up to five characters, laid out like the physical buttons.
void buttonMap(Adafruit_SSD1306 &display, int y, const char *leftUp,
               const char *rightUp, const char *leftDown, const char *rightDown);
// Cleared, outlined box over the middle of a game.
void panel(Adafruit_SSD1306 &display);
void paused(Adafruit_SSD1306 &display);
}
