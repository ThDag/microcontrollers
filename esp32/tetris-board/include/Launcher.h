#pragma once

#include "App.h"

class Launcher {
public:
  const App *update(const Buttons &buttons, uint32_t now);
  void draw(Adafruit_SSD1306 &display) const;

private:
  void select(int direction, uint32_t now);

  int selected = 0;
  int direction = 0;
  uint32_t movedAt = 0;
};
