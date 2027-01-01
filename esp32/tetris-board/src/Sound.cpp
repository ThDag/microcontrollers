#include "Sound.h"
#include <Arduino.h>
#include "Board.h"
#include "Settings.h"

namespace Sound {
namespace {
constexpr uint8_t Channel = 0;
// Echo, plus audio still waiting in the microphone's buffers.
constexpr uint32_t FadeMs = 80;

const Note *next = nullptr;
size_t left = 0; // notes, counting the one playing
Priority current = Quiet;
uint32_t noteEnds = 0, endedAt = 0;
uint16_t output = 0;
bool used = false;
Note single;

void drive(uint16_t hz) {
  if (hz == output)
    return;
  output = hz;
  if (hz)
    ledcWriteTone(Channel, hz);
  else
    ledcWrite(Channel, 0); // holds the pin low, so no current flows in the coil
}

void startNote(uint32_t now) {
  drive(next->hz);
  noteEnds = now + next->ms;
}
}

void begin() {
  ledcSetup(Channel, 2000, 10);
  ledcWrite(Channel, 0);
  attach();
}

void attach() { ledcAttachPin(Board::Buzzer, Channel); }

void play(const Note *notes, size_t count, Priority priority) {
  if (!Settings::sound() || (left && priority < current))
    return;
  next = notes;
  left = count;
  current = priority;
  used = true;
  startNote(millis());
}

void tone(uint16_t hz, uint16_t ms, Priority priority) {
  if (left && priority < current)
    return; // `single` may be the note playing now
  single = {hz, ms};
  play(&single, 1, priority);
}

void stop() {
  if (left)
    endedAt = millis();
  left = 0;
  drive(0);
}

void update(uint32_t now) {
  if (!left || static_cast<int32_t>(now - noteEnds) < 0)
    return;
  if (left == 1)
    return stop();
  --left;
  ++next;
  startNote(now);
}

bool audible() { return left || (used && millis() - endedAt < FadeMs); }

void screenChange(GameFlow::Screen before, const GameFlow &flow, GameFlow::Event event) {
  if (event == GameFlow::Start)
    play(Start);
  else if (event == GameFlow::Option)
    play(Select);
  else if (before == GameFlow::Paused && flow.screen == GameFlow::Playing)
    play(Resume);
  else if (before == GameFlow::Result && flow.screen == GameFlow::Title)
    play(Back);
}

void result(bool record) {
  if (record)
    play(Record, Important);
  else
    play(GameOver, Important);
}
}
