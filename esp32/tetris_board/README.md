# Deneyap Kart app firmware

The board boots into an OLED launcher with **Tetris**, **Snake**, and **Buttons**.

## Wiring and controls

| Left side | Right side |
| --- | --- |
| **Top · D6 / GPIO18** | **Top · D1 / GPIO22** |
| **Bottom · D8 / GPIO0** | **Bottom · D4 / GPIO21** |

Each button connects its pin to GND when pressed. The firmware uses internal pull-ups. Leave D8 released when powering on or resetting. It shares the board's BOOT pin. [Deneyap Kart pin table](https://cdn.deneyapkart.org/media-v2/cke-uploads/2024/05/30/dydk_detaylpinozellikleritablosu.pdf)

The SSD1306 display uses the existing 128×64 I²C wiring on SDA and SCL, address `0x3C`, and portrait rotation. Wiring constants live in [Board.h](include/Board.h).

| Button | Launcher | Tetris | Snake |
| --- | --- | --- | --- |
| Left top (D6) | Previous app | Move left | Turn left |
| Left bottom (D8) | Next app | Move right | Turn down |
| Right top (D1) | | Rotate | Turn up |
| Right bottom (D4) | Open selected app | Hard drop or retry after game over | Start, turn right, or retry |

Hold **both left buttons** for about **0.7 seconds** inside an app to return to the launcher. In **Buttons**, a square fills when its corresponding physical button is held.

## Build and upload

Run `pio run` from this folder to check the build. With the board connected over USB, run `pio run -t upload` to flash it.

## Add an app

Create a `.cpp` file in [src/apps](src/apps) that includes [App.h](include/App.h). Define an `extern const App` with a menu name of up to nine characters and callbacks for opening, updating, and drawing. Declare it and add its address to the `apps` array in [Launcher.cpp](src/Launcher.cpp).

The update callback receives the shared debounced buttons and the current time in milliseconds. Keep it nonblocking so the firmware can continue polling input. Draw into the supplied display buffer. The main loop clears and sends the buffer to the OLED.
