# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Arduino/PlatformIO firmware for a handheld built from a Deneyap Kart (ESP32), a 128×64 SSD1306 OLED used upright (64×128), and two buttons on each side of the screen. README.md is the user manual: controls, wiring and app behavior. Update it when those change. This folder is one project inside a larger git repository (`lowlevel`).

## Commands

```sh
pio run                      # build; also fetches the libraries the tests need
pio run -t upload            # flash over USB
pio device monitor           # serial at 115200
tests/run.sh                 # all host tests, in parallel, no board needed
tests/run.sh .pio/shots      # same, and save simulated screens as PBM images
```

Single suites (after `tests/run.sh` has created `.pio/tests`):

```sh
c++ -std=c++11 -Iinclude tests/game_logic.cpp src/Tetris.cpp src/Snake.cpp -o .pio/tests/game_logic && .pio/tests/game_logic
c++ -std=c++11 -Iinclude tests/tilt_games.cpp src/GravityMaze.cpp src/Jetpack.cpp -o .pio/tests/tilt_games && .pio/tests/tilt_games
node tests/mic_player.cjs    # the web page in web/mic.html
```

`mouse_motion.cpp` and `mic_audio.cpp` test header-only code and need no extra sources. There is no linter. Code must compile as C++11.

## Architecture

**Shell.** `src/main.cpp` owns the loop: poll buttons, handle dimming and sleep, update the launcher or active app, then either send one page of the current frame or render a new one. Apps are `App` structs of callbacks (`include/App.h`), registered in the `apps` array in `src/Launcher.cpp`. The shell, not the app, handles the two-button menu shortcut, waits for buttons to be released after switching apps, and calls `pause` when the shortcut starts or the board goes to sleep.

**Nothing may block the loop.** Rendering only fills the framebuffer. `Screen` compares it with what the panel holds and sends changed bytes one page per loop, so never call Adafruit's `display()`. The simulator fails if one loop spends over 5 ms on the bus. The OLED and the LSM6DSM motion sensor share that I²C bus.

**Rules are separate from presentation.** `src/{Tetris,Snake,GravityMaze,Jetpack}.cpp` are Arduino-free, seeded and stepped by elapsed milliseconds, so host tests can drive them. The matching files in `src/apps/` handle screens, input and records. `TiltGame` supplies calibration and the title/pause/result flow to both tilt games.

**Motion.** `BoardGyro` converts readings to the upright controller frame (the board is mounted with its top pointing right). `TiltFilter` and `MouseMotion` only see that frame.

**Radios.** `MicNetwork` callbacks run on the Wi-Fi and HTTP tasks, and `BluetoothMouse` callbacks on the BLE task. They only exchange atomics and one bounded frame with the loop. Bluetooth stays initialized after Mouse is first opened, so `nap()` must not enter light sleep while `btStarted()`.

**Simulator.** `tests/firmware.cpp` runs the real `setup()`/`loop()`, apps and Adafruit drivers against the stubs in `tests/sim/`, decoding actual I²C traffic. `MicNetwork` and `BluetoothMouse` are replaced at their header interfaces, so changes to them need a check on hardware. New Arduino or ESP-IDF calls elsewhere usually need a stub. CPU time is not modeled, only bus time and delays. Its script navigates the launcher by position, so reordering `apps` means updating it.

## Constraints

- D8 is GPIO0, the BOOT pin: holding it during reset stops the firmware from starting.
- The CPU runs at 160 MHz, and MicStream drops to 80. Avoid 240: it uses a different PLL setting, and switching while Bluetooth is up can break the radio.
- Tilt game records are in the Preferences namespace `tilt-games`, and everything else is in `board` through `Store`. Maze records are keyed by level name, so renaming a level loses its record.
- A text line fits 10 characters (6 pixels each). App names are limited to 9.
