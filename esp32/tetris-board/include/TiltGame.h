#pragma once

#include "App.h"
#include "Tilt.h"
#include <Preferences.h>

class TiltGame {
public:
  enum Screen { Title, Playing, Paused, Result };
  enum Event { None, Start, Select };

  void open();
  void close();
  Event update(const Buttons &buttons, uint32_t now);
  void finish(uint32_t now);
  void drawControls(Adafruit_SSD1306 &display, const char *option) const;

  Screen screen;
  Tilt tilt;
  uint32_t elapsedMs;
  Preferences records;

private:
  void calibrate(uint32_t now);
  TiltFilter filter;
  uint32_t lastUpdate, lastPoll, lastSample, finishedAt;
  bool sensor;
  uint8_t turns;
};

void centered(Adafruit_SSD1306 &display, int y, const char *text, int size = 1);
void prompt(Adafruit_SSD1306 &display, const char *text);
