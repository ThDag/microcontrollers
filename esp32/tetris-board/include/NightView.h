#pragma once

#include "Lighthouse.h"

// The first-person picture for Lighthouse. Draws straight into an SSD1306
// framebuffer (1024 bytes) for the upright 64 x 128 orientation.
namespace Lighthouse {
void drawNight(uint8_t *buffer, const Game &game);
// The lighthouse and its turning beam, on the rows above `bottom`.
void drawTitle(uint8_t *buffer, uint32_t ms, int bottom);
// Where a place is in the picture just drawn. Returns false if it is behind the viewer.
bool onScreen(Vec place, float height, int &x, int &y);
}
