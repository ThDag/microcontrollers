#pragma once

#include "App.h"

class Launcher {
public:
  const App *update(const Buttons &buttons);
  void draw(Adafruit_SSD1306 &display) const;

private:
  size_t selected = 0;
};
