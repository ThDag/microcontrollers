#include "Screen.h"
#include <Wire.h>
#include "Board.h"

Screen::Screen()
    : Adafruit_SSD1306(Board::OledWidth, Board::OledHeight, &Wire, -1,
                       Board::BusHz, Board::BusHz) {}

bool Screen::start() {
  if (!begin(SSD1306_SWITCHCAPVCC, Board::OledAddress, true, false))
    return false;
  setRotation(Board::OledRotation);
  clearDisplay();
  return true;
}

bool Screen::sendPage(int index) {
  const uint8_t *next = getBuffer() + index * PageBytes;
  uint8_t *old = shown + index * PageBytes;
  int first = 0, last = PageBytes - 1;
  if (!(unknown & (1 << index))) {
    while (first <= last && next[first] == old[first])
      ++first;
    if (first > last)
      return false;
    while (next[last] == old[last])
      --last;
  }

  // Stays set if a transfer fails, so the next frame resends the whole page.
  unknown |= 1 << index;
  Wire.beginTransmission(Board::OledAddress);
  const uint8_t window[] = {0x00, // command stream
                            SSD1306_PAGEADDR, uint8_t(index), uint8_t(index),
                            SSD1306_COLUMNADDR, uint8_t(first), uint8_t(last)};
  Wire.write(window, sizeof(window));
  bool ok = Wire.endTransmission() == 0;
  // Wire buffers 128 bytes, including the control byte.
  constexpr int Chunk = 96;
  for (int at = first; ok && at <= last; at += Chunk) {
    const int count = min(Chunk, last - at + 1);
    Wire.beginTransmission(Board::OledAddress);
    Wire.write(uint8_t(0x40)); // data stream
    Wire.write(next + at, count);
    ok = Wire.endTransmission() == 0;
  }
  if (ok) {
    memcpy(old + first, next + first, last - first + 1);
    unknown &= ~(1 << index);
  }
  return true;
}

void Screen::flushPage() {
  // Unchanged pages cost nothing, so skip ahead to one that needs sending.
  while (page < Pages && !sendPage(page++)) {
  }
}

void Screen::setBrightness(uint8_t contrast) {
  if (contrast == brightness)
    return;
  brightness = contrast;
  ssd1306_command(SSD1306_SETCONTRAST);
  ssd1306_command(contrast);
}

void Screen::setPower(bool on) {
  ssd1306_command(on ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF);
}
