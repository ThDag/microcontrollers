#pragma once

#include <stdint.h>

enum class ButtonId : uint8_t { LeftUp, LeftDown, RightUp, RightDown, Count };

struct ButtonInput {
  bool held = false;
  bool pressed = false;  // true for one update
  bool repeated = false; // true for one update, at the repeat rate
  uint32_t changedAt = 0;

  bool action() const { return pressed || repeated; }
  uint32_t heldFor(uint32_t now) const { return held ? now - changedAt : 0; }
};

// Reports a press as soon as two readings agree, then ignores contact bounce.
// Waiting for the bounce to end first would delay every press.
class Button {
public:
  static constexpr uint32_t BounceMs = 20;
  static constexpr uint32_t RepeatDelayMs = 200, RepeatEveryMs = 55;

  void sample(bool down, uint32_t now) {
    input.pressed = input.repeated = false;
    const bool steady = down == raw;
    raw = down;
    if (steady && down != input.held && now - input.changedAt >= BounceMs) {
      input.held = input.pressed = down;
      input.changedAt = now;
      repeatAt = now + RepeatDelayMs;
    } else if (input.held && static_cast<int32_t>(now - repeatAt) >= 0) {
      input.repeated = true;
      repeatAt = now + RepeatEveryMs;
    }
  }

  ButtonInput input;
  bool raw = false;

private:
  uint32_t repeatAt = 0;
};

class Buttons {
public:
  void begin();
  void poll(uint32_t now);
  const ButtonInput &operator[](ButtonId id) const {
    return buttons[static_cast<uint8_t>(id)].input;
  }
  bool anyHeld() const;

private:
  Button buttons[static_cast<uint8_t>(ButtonId::Count)];
};
