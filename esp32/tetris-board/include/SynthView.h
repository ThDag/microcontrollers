#pragma once

#include "Synth.h"

// The moving picture behind the synth. Draws straight into an SSD1306
// framebuffer (1024 bytes) for the upright 64 x 128 orientation.
namespace Synth {
class View {
public:
  void reset(const Engine &engine);
  void draw(uint8_t *buffer, const Engine &engine, uint32_t ms);
  // The player's own beat, on the rows above EditorBottom. The drum in `row`
  // is the big ring, and `at` is the step the next press changes.
  void drawEditor(uint8_t *buffer, const Engine &engine, int row, int at, uint32_t ms);
  static constexpr int NameTop = 71, NameBottom = 82; // left empty for the drum's name
  static constexpr int EditorBottom = 101;

private:
  void neon(const Engine &e);
  void acid(const Engine &e);
  void midnight(const Engine &e);
  void lofi(const Engine &e);
  void arcade(const Engine &e);
  void dubstep(const Engine &e);
  void sequence(const Engine &e);
  void orb(const Engine &e);
  void keys(const Engine &e);

  struct Spark { float x, y, vx, vy, life; } sparks[14];
  int nextSpark;
  float waves[3];     // shock waves from the snare, as a radius. 0 when idle.
  float flips[3];     // waves that turn the picture inside out
  int nextWave, nextFlip;
  uint32_t notes, snares, kicks, drops; // already shown
  float spin, lean, time;
  float radius[RowCount], cursor; // of the editor, on their way to where they belong
};

// Waves behind the name on the title screen, on the rows above `bottom`.
void drawTitle(uint8_t *buffer, uint32_t ms, int bottom);
}
