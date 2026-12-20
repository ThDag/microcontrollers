#pragma once

#include <Adafruit_SSD1306.h>
#include "Buttons.h"

struct App {
  const char *name;
  void (*open)();
  void (*update)(const Buttons &buttons, uint32_t now);
  void (*draw)(Adafruit_SSD1306 &display);
};
