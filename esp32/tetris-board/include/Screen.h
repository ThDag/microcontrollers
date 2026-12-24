#pragma once

#include <Adafruit_SSD1306.h>

// The library's display() sends all 1024 bytes and blocks for about 25 ms.
// This sends only the bytes that changed, at most one 128-byte page per call,
// so buttons and motion are still read while a frame is on its way.
class Screen : public Adafruit_SSD1306 {
public:
  Screen();
  bool start();

  void present() { page = 0; }
  bool busy() const { return page < Pages; }
  void flushPage();

  void setBrightness(uint8_t contrast);
  void setPower(bool on);

private:
  static constexpr int Pages = 8, PageBytes = 128;
  bool sendPage(int index);

  uint8_t shown[Pages * PageBytes]; // what the panel currently holds
  uint8_t unknown = 0xFF;           // pages whose panel contents are not known
  int page = Pages;
  int brightness = -1;
};
