#pragma once

#include <Adafruit_SSD1306.h>
#include "Buttons.h"

// One entry in the launcher. Only the first five fields are required; leave
// the rest out of the initializer to get the default behavior.
struct App {
  const char *name;
  const char *icon; // 16 rows of 16 characters, '#' is lit (see Icons.h)
  void (*open)();
  void (*update)(const Buttons &buttons, uint32_t now);
  void (*draw)(Adafruit_SSD1306 &display);

  void (*close)();
  // Called when the player starts holding the menu shortcut, and before sleep.
  void (*pause)();
  // Return false to skip drawing an unchanged frame.
  bool (*needsRedraw)();
  // Return true while the app is in use without anyone touching a button.
  bool (*keepAwake)();
  // Use the right buttons for the menu shortcut instead of the left.
  bool homeOnRight;
};
