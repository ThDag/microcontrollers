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

void pad(Adafruit_SSD1306 &display, int x, int y, uint8_t buttons, uint16_t color) {
  for (int i = 0; i < 4; ++i) { // ButtonId order: down the left, then the right
    const int left = x + i / 2 * 5, top = y + i % 2 * 5;
    if (buttons & (1 << i))
      display.fillRect(left, top, 4, 4, color);
    else
      display.fillRect(left + 1, top + 1, 2, 2, color);
  }
}

void hintAt(Adafruit_SSD1306 &display, int x, int y, ButtonId id, const char *text) {
  pad(display, x, y - 1, only(id));
  display.setCursor(x + 12, y);
  display.print(text);
}

void hint(Adafruit_SSD1306 &display, int y, ButtonId id, const char *text) {
  hintAt(display, (Width - 11 - static_cast<int>(strlen(text)) * 6) / 2, y, id, text);
}

void prompt(Adafruit_SSD1306 &display, const char *text) {
  display.fillRoundRect(1, 111, 62, 16, 3, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  const int x = (Width - 11 - static_cast<int>(strlen(text)) * 6) / 2;
  pad(display, x, 114, only(ButtonId::RightDown), SSD1306_BLACK);
  display.setCursor(x + 12, 115);
  display.print(text);
  display.setTextColor(SSD1306_WHITE);
}

void tiny(Adafruit_SSD1306 &display, int x, int y, const char *text) {
  display.setFont(&TomThumb);
  display.setCursor(x, y + 5); // this font is positioned by its baseline
  display.print(text);
  display.setFont(nullptr);
}

void sprite(Adafruit_SSD1306 &display, int x, int y, int width, const char *art,
            int scale) {
  for (int i = 0; art[i]; ++i) {
    if (art[i] == '#' || art[i] == 'o')
      display.fillRect(x + i % width * scale, y + i / width * scale, scale, scale,
                       art[i] == '#' ? SSD1306_WHITE : SSD1306_BLACK);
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

void panel(Adafruit_SSD1306 &display, int y) {
  display.fillRect(0, y, 64, 50, SSD1306_BLACK);
  display.drawRoundRect(0, y + 1, 64, 48, 3, SSD1306_WHITE);
}

void paused(Adafruit_SSD1306 &display, int y) {
  panel(display, y);
  centered(display, y + 5, "PAUSED");
  hint(display, y + 17, ButtonId::RightDown, "Resume");
  hint(display, y + 28, ButtonId::RightUp, "Restart");
  menuHint(display, y + 40);
}

void best(Adafruit_SSD1306 &display, int y, uint32_t value) {
  char text[16];
  snprintf(text, sizeof(text), value < 100000 ? "BEST %lu" : "%lu",
           static_cast<unsigned long>(value));
  centered(display, y, text);
}

void title(Adafruit_SSD1306 &display, const char *text) {
  centered(display, 2, text);
  display.drawFastHLine(2, 12, 60, SSD1306_WHITE);
}

void menuHint(Adafruit_SSD1306 &display, int y) {
  pad(display, 2, y - 2, only(ButtonId::LeftUp) | only(ButtonId::LeftDown));
  tiny(display, 14, y, "HOLD FOR MENU");
}
}
