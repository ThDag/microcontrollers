#pragma once

#include "App.h"
#include "GameFlow.h"
#include "Tilt.h"
#include <Preferences.h>

// GameFlow plus motion. Play cannot start until the resting position is known.
class TiltGame : public GameFlow {
public:
  void open();
  void close();
  Event update(const Buttons &buttons, uint32_t now);
  void drawControls(Adafruit_SSD1306 &display) const;
  // What to do while the resting position is not known. Returns false once it is.
  bool drawWaiting(Adafruit_SSD1306 &display, int y) const;

  Tilt tilt;
  TiltFilter filter;
  GyroRates rates;
  Acceleration acceleration;
  Preferences records;
  // False for a game whose controls are the same at any mounting angle.
  bool rotates = true;

private:
  void calibrate(uint32_t now);
  uint32_t lastPoll, lastSample;
  bool sensor;
  uint8_t turns;
};
