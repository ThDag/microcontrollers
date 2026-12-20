#include "Buttons.h"
#include "Board.h"

namespace {
constexpr uint8_t pins[] = {
    Board::LeftUp, Board::LeftDown, Board::RightUp, Board::RightDown};
constexpr uint8_t count = static_cast<uint8_t>(ButtonId::Count);
static_assert(sizeof(pins) / sizeof(pins[0]) == count, "Map every button");
}

void Buttons::begin() {
  for (uint8_t pin : pins)
    pinMode(pin, INPUT_PULLUP);
}

void Buttons::poll(uint32_t now) {
  for (uint8_t i = 0; i < count; ++i) {
    State &state = states[i];
    ButtonInput &input = state.input;
    input.pressed = false;
    input.repeated = false;

    const bool reading = digitalRead(pins[i]) == LOW;
    if (reading != state.raw) {
      state.raw = reading;
      state.changedAt = now;
    }

    if (state.raw != input.held && now - state.changedAt >= 25) {
      input.held = state.raw;
      if (input.held) {
        input.pressed = true;
        state.repeating = false;
        state.repeatAt = now;
      }
    }

    const uint32_t repeatInterval = state.repeating ? 85 : 280;
    if (input.held && now - state.repeatAt >= repeatInterval) {
      input.repeated = true;
      state.repeating = true;
      state.repeatAt = now;
    }
  }
}

const ButtonInput &Buttons::operator[](ButtonId id) const {
  return states[static_cast<uint8_t>(id)].input;
}

bool Buttons::anyHeld() const {
  for (const State &state : states) {
    if (state.input.held || state.raw)
      return true;
  }
  return false;
}
