#pragma once

#include <stddef.h>
#include <stdint.h>
#include "GameFlow.h"

// Short tunes on the buzzer, one note at a time. Nothing here waits: play()
// starts a tune and update() moves it along from the main loop.
namespace Sound {
struct Note {
  uint16_t hz, ms; // 0 Hz is a rest. Keep notes at 100 Hz or more, see main.cpp.
};
// A tune only interrupts one that matters as much or less.
enum Priority : uint8_t { Quiet, Normal, Important };

void begin();
void attach(); // takes the buzzer back after Speaker
void update(uint32_t now);
void play(const Note *notes, size_t count, Priority priority); // keeps the pointer
template <size_t N> void play(const Note (&notes)[N], Priority priority = Normal) {
  play(notes, N, priority);
}
void tone(uint16_t hz, uint16_t ms, Priority priority = Normal);
void stop();
// True while the microphone may hear the buzzer. Ignore what it picks up then.
bool audible();

// The sounds of the screens GameFlow moves between, given the one before.
void screenChange(GameFlow::Screen before, const GameFlow &flow, GameFlow::Event event);
void result(bool record);

// Shared by every app. Small buzzers are loudest around 2 to 3 kHz.
constexpr Note Boot[] = {{1047, 70}, {1319, 70}, {1568, 70}, {2093, 140}};
constexpr Note Select[] = {{1760, 14}};
constexpr Note Open[] = {{1319, 35}, {1976, 45}};
constexpr Note Back[] = {{1976, 35}, {1319, 45}};
constexpr Note Pause[] = {{1568, 50}, {0, 30}, {1175, 70}};
constexpr Note Resume[] = {{1175, 50}, {0, 30}, {1568, 70}};
constexpr Note Start[] = {{1047, 60}, {1568, 60}, {2093, 110}};
constexpr Note Ready[] = {{2093, 30}, {0, 30}, {2637, 50}};
constexpr Note Error[] = {{330, 120}, {0, 50}, {262, 220}};
constexpr Note Record[] = {{1568, 90}, {0, 20}, {1568, 60}, {0, 20},  {1568, 60},
                           {2093, 160}, {1760, 110}, {2093, 110}, {2637, 300}};
constexpr Note GameOver[] = {{1047, 130}, {988, 130}, {932, 130}, {880, 320}};
}
