# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Arduino/PlatformIO firmware for a handheld built from a Deneyap Kart (ESP32), a 128×64 SSD1306 OLED used upright (64×128), and two buttons on each side of the screen. README.md is the user manual: controls, wiring and app behavior. Update it when those change. This folder is one project inside a larger git repository (`lowlevel`).

## Commands

```sh
pio run                      # build; also fetches the libraries the tests need
pio run -t upload            # flash over USB
pio device monitor           # serial at 115200
tests/run.sh                 # all host tests, in parallel, no board needed
tests/run.sh .pio/shots      # same, and save simulated screens (PBM) and the synth (WAV)
```

Single suites (after `tests/run.sh` has created `.pio/tests`):

```sh
c++ -std=c++11 -Iinclude tests/game_logic.cpp src/Tetris.cpp src/Snake.cpp src/GameFlow.cpp -o .pio/tests/game_logic && .pio/tests/game_logic
c++ -std=c++11 -Iinclude tests/tilt_games.cpp src/GravityMaze.cpp -o .pio/tests/tilt_games && .pio/tests/tilt_games
c++ -std=c++11 -Iinclude tests/panic.cpp src/Panic.cpp -o .pio/tests/panic && .pio/tests/panic
c++ -std=c++11 -O2 -Iinclude tests/lighthouse.cpp src/Lighthouse.cpp -o .pio/tests/lighthouse && .pio/tests/lighthouse
c++ -std=c++11 -O2 -Iinclude tests/synth.cpp src/Synth.cpp -o .pio/tests/synth && .pio/tests/synth
node tests/mic_player.cjs    # the web page in web/mic.html
```

`mouse_motion.cpp` and `mic_audio.cpp` test header-only code and need no extra sources. There is no linter. Code must compile as C++11.

## Architecture

**Shell.** `src/main.cpp` owns the loop: poll buttons, handle dimming and sleep, update the launcher or active app, then either send one page of the current frame or render a new one. Apps are `App` structs of callbacks (`include/App.h`), registered in the `apps` array in `src/Launcher.cpp`. The shell, not the app, handles the two-button menu shortcut, waits for buttons to be released after switching apps, and calls `pause` when the shortcut starts or the board goes to sleep.

**Nothing may block the loop.** Rendering only fills the framebuffer. `Screen` compares it with what the panel holds and sends changed bytes one page per loop, so never call Adafruit's `display()`. The simulator fails if one loop spends over 5 ms on the bus. The OLED and the LSM6DSM motion sensor share that I²C bus.

**Rules are separate from presentation.** `src/{Lighthouse,Panic,Tetris,Snake,GravityMaze}.cpp` are Arduino-free, seeded and stepped by elapsed milliseconds, so host tests can drive them. The matching files in `src/apps/` handle screens, input and records. `GameFlow` owns the title/pause/result screens and their button meanings for every game; `TiltGame` extends it with calibration for Lighthouse, Panic, Gravity Maze and Synth. In Panic, a new micro-game needs a `Kind`, a time limit and rules in `src/Panic.cpp`, a command and picture in `src/apps/Panic.cpp`, and a strategy for the bot in `tests/panic.cpp`, which checks it can be won at top speed but not by idling.

**Lighthouse** has a third part: `src/NightView.cpp` draws the 3D scene straight into the SSD1306 framebuffer, also without Arduino code, and `src/apps/Lighthouse.cpp` adds the text on top. It must stay fast: skip pixels nothing lights, and avoid `double` math, which the ESP32 does in software. The lamp cone on screen (`aimLamp`) and the rule for what is lit (`Game::beamOn`) have to agree. The story nights use fixed seeds in `plans`, so changing how `Game::build` draws random numbers changes every map. `tests/lighthouse.cpp` rows all of them with a bot and checks that pointing the lamp straight ahead is not enough. Progress is one value per night, `lh0` to `lh7`: stars in the low byte, then a bit per person saved.

**One quit gesture.** Holding both left buttons leaves every app, so apps must not give that pair another use.

**No pin names on screen.** D1, D4, D6 and D8 are wiring details for `Board.h` and the README wiring table. Show buttons with `Ui::prompt`, `Ui::hint` or `Ui::buttonMap`, which use their positions.

**Motion.** `BoardGyro` converts readings to the upright controller frame (the board is mounted with its top pointing right). `TiltFilter` and `MouseMotion` only see that frame. `TiltFilter::turn` gives turning around the vertical at any holding angle, and the filter keeps correcting gyro drift whenever the board is nearly still.

**Microphone.** Always read it through `Microphone`: the ESP32 returns each pair of 16-bit mono samples reversed (measured on this board), and `restoreOrder` undoes that. The page in `web/mic.html` resamples the stream as one continuous signal, because converting each message separately is audible. It is served over plain HTTP, so AudioWorklet is unavailable.

**Sound.** `Sound` plays short tunes on the buzzer with LEDC, one note at a time, moved along by the loop. Tunes are `Note` arrays with a priority, kept next to the app that uses them. The rules stay silent: apps compare the game before and after a step to decide what to play. The microphone hears the buzzer, so anything that listens must discard samples while `Sound::audible()`, and nothing may sound while MicStream captures or during Panic's Blow. Stop the sound before blocking work or light sleep, or a note stays on and heats the coil.

**Synth.** `src/Synth.cpp` (engine) and `src/SynthView.cpp` (picture) have no Arduino code. The engine renders samples on demand, and `Speaker` streams them to the buzzer pin as PDM over I2S0, the same unit the microphone uses. The app tops up 33 ms of buffer every loop, so nothing in Synth may take longer than that. Per-sample code must avoid `double`, `sinf` and division where it can. A small buzzer plays little below 500 Hz, so give sounds their character above that. The player's own beat is `Engine::own`, after the built-in `beats`, and the app saves it when the editor or the song stops, because writing flash can interrupt the audio.

**Radios.** `MicNetwork` callbacks run on the Wi-Fi and HTTP tasks, and `BluetoothMouse` callbacks on the BLE task. They only exchange atomics and a bounded single-producer queue with the loop. Bluetooth stays initialized after Mouse is first opened, so `nap()` must not enter light sleep while `btStarted()`.

**Simulator.** `tests/firmware.cpp` runs the real `setup()`/`loop()`, apps and Adafruit drivers against the stubs in `tests/sim/`, decoding actual I²C traffic. `MicNetwork` and `BluetoothMouse` are replaced at their header interfaces, so changes to them need a check on hardware. New Arduino or ESP-IDF calls elsewhere usually need a stub. CPU time is not modeled, only bus time and delays. Its script navigates the launcher by position, so reordering `apps` means updating it.

## Constraints

- D8 is GPIO0, the BOOT pin: holding it during reset stops the firmware from starting.
- The CPU runs at 160 MHz, and MicStream drops to 80. Avoid 240: it uses a different PLL setting, and switching while Bluetooth is up can break the radio.
- Tilt game records are in the Preferences namespace `tilt-games`, and everything else is in `board` through `Store`. Maze records are keyed by level name, so renaming a level loses its record.
- A text line fits 10 characters (6 pixels each). App names are limited to 10.
