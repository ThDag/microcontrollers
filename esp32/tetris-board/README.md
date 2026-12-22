# Deneyap Kart app firmware

The OLED launcher includes **Tetris**, **Snake**, **Buttons**, **Mouse**, **Grav Maze** (Gravity Maze), and **Jetpack** (Jetpack Escape).

## Wiring and controls

| Left side | Right side |
| --- | --- |
| **Top · D6 / GPIO18** | **Top · D1 / GPIO22** |
| **Bottom · D8 / GPIO0** | **Bottom · D4 / GPIO21** |

Each button connects its pin to GND when pressed. The firmware uses internal pull-ups. Leave D8 released when powering on or resetting. It shares the board's BOOT pin. [Deneyap Kart pin table](https://cdn.deneyapkart.org/media-v2/cke-uploads/2024/05/30/dydk_detaylpinozellikleritablosu.pdf)

The SSD1306 display uses the existing 128×64 I²C wiring on SDA and SCL, address `0x3C`, and portrait rotation. Wiring constants live in [Board.h](include/Board.h).

Mount the Deneyap Kart component side up with its **top pointing right** when the OLED text is upright. [BoardGyro.h](include/BoardGyro.h) rotates both motion sensors by 90° clockwise for Gravity Maze, Jetpack Escape and Mouse. The first run after this change ignores any old manual tilt rotation. Game records are preserved.

| Button | Launcher | Tetris | Snake |
| --- | --- | --- | --- |
| Left top (D6) | Previous app | Move left | Turn left |
| Left bottom (D8) | Next app | Move right | Turn down |
| Right top (D1) | | Rotate | Turn up |
| Right bottom (D4) | Open selected app | Hard drop or retry after game over | Start, turn right, or retry |

Hold **both left buttons** for about **0.7 seconds** in any game or Buttons to return to the launcher. In **Buttons**, a square fills when its corresponding physical button is held.

## Tilt games

![Simulated OLED gameplay with Gravity Maze on the left and Jetpack Escape on the right](docs/tilt-games.gif)

Open **Grav Maze** or **Jetpack** with D4. Hold the board still and roughly level for half a second. Check the dot in the square before starting. When you lower the right edge, the dot should move right. If the display is mounted at another angle, tap **D6** to rotate the controls in quarter turns. **D8** sets a new neutral position. Both work on the title and pause screens. Both games share the saved rotation.

Press **D4** to play. **D1** pauses the game. While paused, use **D4** to resume or **D1** to restart. If the sensor stops responding, play pauses automatically. Tap D8 to retry, hold still, then press D4 to resume.

### Gravity Maze

Tilt to roll the marble. Hold **D4** to brake. Collect three diamonds to open the checkered finish. The circles marked with an X are pits. Falling costs three seconds and returns you to the last diamond you collected.

Clear eight courses, earning one medal for finishing, one for avoiding every pit, and one for beating or matching the par time. **D4** advances after a finish and **D1** retries the same course. On the title screen, **D1** cycles through unlocked courses. Best times and unlocked courses survive a reset.

### Jetpack Escape

Tilt left and right to steer. The pilot climbs automatically. Fly through rings, dodge spiked mines and stay inside the cavern as it narrows and speeds up. Hold **D4** to slow the cave while keeping full steering speed. The bar below the score shows remaining slow motion. Release D4 or collect rings to recharge.

Consecutive rings raise the bonus up to 5×. Fill the five boxes to earn a shield that absorbs one crash. After a crash, press **D4** to fly again. The board saves your high score.

## Bluetooth mouse

1. Select **Mouse** and press D4. Release the buttons and leave the board still on a desk until the calibration bar disappears. Movement restarts the measurement.
2. In the computer's Bluetooth settings, pair with **Air Mouse**. The OLED shows **Connected** when the computer is ready for mouse reports.
3. Hold the board roughly level, component side up. Turn it left or right to move horizontally. Tip the far edge up or down to move vertically. Stop rotating to stop the pointer.

| Button | Mouse action |
| --- | --- |
| Upper left (D6) | Left click. Hold while moving to drag. |
| Lower left (D8) | Right click. Hold for a sustained press. |
| Upper right (D1) | Tap to cycle through medium, fast, and slow. If vertical movement is reversed or responds to sideways tilt, hold for 0.7 seconds and release to cycle the pitch axis. |
| Lower right (D4) | Tap to recalibrate or retry a gyro error. Hold for at least 0.7 seconds to reposition the board without moving the pointer. |
| Both right (D1 + D4) | Hold for 0.7 seconds to disconnect and return to the launcher. |

Mouse uses the [Deneyap Kart's built-in LSM6DSM](https://magaza.deneyapkart.org/en/product/detail/deneyap-kart) on the OLED bus. It measures the resting offset over 104 samples, filters small movements, and increases sensitivity for faster turns. The default pitch axis is −Y on the physical sensor. Speed and axis selections last until reset. The Bluetooth battery indicator is fixed at 100% for USB power.

The board advertises only while Mouse is open. If pairing fails after a reset, forget **Air Mouse** on the computer and pair again.

## Build and upload

Run `pio run` from this folder to check the build. With the board connected over USB, run `pio run -t upload` to flash it.

To check motion, maze routes, scoring and cave generation without a board, run the host tests after building.

```sh
c++ -std=c++11 -Iinclude tests/mouse_motion.cpp -o .pio/mouse-motion-test
.pio/mouse-motion-test
c++ -std=c++11 -Iinclude tests/tilt_games.cpp src/GravityMaze.cpp src/Jetpack.cpp -o .pio/test-games
.pio/test-games
```

## Add an app

Create a `.cpp` file in [src/apps](src/apps) that includes [App.h](include/App.h). Define an `extern const App` with a menu name of up to nine characters and callbacks for opening, updating, and drawing. Declare it and add its address to the `apps` array in [Launcher.cpp](src/Launcher.cpp).

The update callback receives the shared debounced buttons and the current time in milliseconds. Keep it nonblocking so the firmware can continue polling input. Draw into the supplied display buffer. The main loop clears and sends the buffer to the OLED.

Optional trailing fields in `App` provide a cleanup callback, a switch to use the right buttons for the launcher shortcut, and a callback to skip unchanged OLED frames.
