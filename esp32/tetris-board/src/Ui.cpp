#include "Ui.h"
#include <Fonts/TomThumb.h>

namespace Ui {
void centered(Adafruit_SSD1306 &display, int y, const char *text, int size) {
  display.setTextSize(size);
  display.setCursor((Width - static_cast<int>(strlen(text)) * 6 * size + size) / 2, y);
  display.print(text);
  display.setTextSize(1);
}

void centered(Adafruit_SSD1306 &display, int y, uint32_t value, int size) {
  char text[11];
  snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(value));
  centered(display, y, text, size);
}

void prompt(Adafruit_SSD1306 &display, const char *text) {
  display.fillRoundRect(1, 111, 62, 16, 3, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  centered(display, 115, text);
  display.setTextColor(SSD1306_WHITE);
}

void tiny(Adafruit_SSD1306 &display, int x, int y, const char *text) {
  display.setFont(&TomThumb);
  display.setCursor(x, y + 5); // this font is positioned by its baseline
  display.print(text);
  display.setFont(nullptr);
}

void icon(Adafruit_SSD1306 &display, int x, int y, const char *art, int scale) {
  for (int i = 0; i < 256; ++i) {
    if (art[i] == '#')
      display.fillRect(x + i % 16 * scale, y + i / 16 * scale, scale, scale,
                       SSD1306_WHITE);
  }
}

void buttonMap(Adafruit_SSD1306 &display, int y, const char *leftUp,
               const char *rightUp, const char *leftDown, const char *rightDown) {
  const char *const labels[] = {leftUp, rightUp, leftDown, rightDown};
  display.drawFastHLine(2, y + 14, 60, SSD1306_WHITE);
  display.drawFastVLine(31, y, 29, SSD1306_WHITE);
  for (int i = 0; i < 4; ++i) {
    const int x = i % 2 * 33, top = y + i / 2 * 16;
    display.setCursor(x + (32 - static_cast<int>(strlen(labels[i])) * 6) / 2, top + 3);
    display.print(labels[i]);
  }
}

void panel(Adafruit_SSD1306 &display) {
  display.fillRect(2, 38, 60, 50, SSD1306_BLACK);
  display.drawRoundRect(3, 39, 58, 48, 3, SSD1306_WHITE);
}

void paused(Adafruit_SSD1306 &display) {
  panel(display);
  centered(display, 45, "PAUSED");
  centered(display, 60, "D4 play");
  centered(display, 72, "D1 again");
}
}
