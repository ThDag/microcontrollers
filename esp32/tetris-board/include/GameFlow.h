#pragma once

#include "Buttons.h"

// Every game moves between the same four screens with the same buttons:
//   Title    D4 start     D1 option
//   Paused   D4 resume    D1 restart
//   Result   D4 continue  D1 title
class GameFlow {
public:
  enum Screen { Title, Playing, Paused, Result };
  enum Event { None, Start, Option };

  void open(uint32_t now);
  void pause();
  // Ignores buttons for `settleMs`, so a last frantic press skips nothing.
  void finish(uint32_t now, uint32_t settleMs = 600);
  // `ready` is false while a game cannot start or resume.
  Event update(const Buttons &buttons, uint32_t now, bool ready = true);
  bool settling(uint32_t now) const { return now - finishedAt < settle; }

  Screen screen = Title;
  uint32_t elapsedMs = 0; // since the last update, limited after a delay

private:
  uint32_t lastUpdate = 0, finishedAt = 0, settle = 0;
};
