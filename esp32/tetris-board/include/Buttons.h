#pragma once

#include <stdint.h>

enum class ButtonId : uint8_t { LeftUp, LeftDown, RightUp, RightDown, Count };

struct ButtonInput {
  bool held = false;
  bool pressed = false;
  bool repeated = false;

  bool action() const { return pressed || repeated; }
};

class Buttons {
public:
  void begin();
  void poll(uint32_t now);
  const ButtonInput &operator[](ButtonId id) const;
  bool anyHeld() const;

private:
  struct State {
    ButtonInput input;
    bool raw = false;
    bool repeating = false;
    uint32_t changedAt = 0;
    uint32_t repeatAt = 0;
  };

  State states[static_cast<uint8_t>(ButtonId::Count)];
};
