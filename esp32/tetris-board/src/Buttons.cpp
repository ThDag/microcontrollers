#include "Buttons.h"
#include "Board.h"

void Buttons::begin() {
  for (uint8_t pin : Board::ButtonPins)
    pinMode(pin, INPUT_PULLUP);
}

void Buttons::poll(uint32_t now) {
  for (uint8_t i = 0; i < Board::ButtonCount; ++i)
    buttons[i].sample(digitalRead(Board::ButtonPins[i]) == LOW, now);
}

bool Buttons::anyHeld() const {
  for (const Button &button : buttons) {
    if (button.input.held || button.raw)
      return true;
  }
  return false;
}
