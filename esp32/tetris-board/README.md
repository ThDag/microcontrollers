# Deneyap Kart app firmware

The OLED launcher includes **Freefall**, **Lighthouse**, **Panic**, **Tetris**, **Snake**, **Grav Maze** (Gravity Maze), **Synth**, **Mouse**, **MicStream**, **Buttons** and **Settings**.

![Simulated launcher, Panic, Tetris, Snake and Settings screens](docs/screens.png)

## Wiring and controls

| Left side | Right side |
| --- | --- |
| **Top · D6 / GPIO18** | **Top · D1 / GPIO22** |
| **Bottom · D8 / GPIO0** | **Bottom · D4 / GPIO21** |

Each button connects its pin to GND when pressed. The firmware uses internal pull-ups. Leave D8 released when powering on or resetting. It shares the board's BOOT pin. [Deneyap Kart pin table](https://cdn.deneyapkart.org/media-v2/cke-uploads/2024/05/30/dydk_detaylpinozellikleritablosu.pdf)

A passive buzzer connects to **D0 / GPIO23** through a 220 Ω resistor, with its other pin to GND. This suits a small 16 Ω buzzer. Do not leave out the resistor.

The SSD1306 display uses the existing 128×64 I²C wiring on SDA and SCL, address `0x3C`, and portrait rotation. Wiring constants live in [Board.h](include/Board.h).

Mount the Deneyap Kart component side up with its **top pointing right** when the OLED text is upright. [BoardGyro.h](include/BoardGyro.h) rotates both motion sensors by 90° clockwise for Freefall, Lighthouse, Panic, Gravity Maze and Mouse. The first run after this change ignores any old manual tilt rotation. Game records are preserved.

On screen, a small picture of the four buttons with one lit shows which to press. These work the same everywhere:

| Buttons | Action |
| --- | --- |
| **Both left**, held 0.7 seconds | Leave any app and return to the launcher |
| **Both left**, let go once the progress bar appears | Pause the game |
| **Lower right** | Open, start, resume or continue |
| **Upper right** | Restart from the pause screen, go to the title from a result, change the option on a title screen |

During play:

| Button | Launcher | Tetris | Snake |
| --- | --- | --- | --- |
| Upper left | Previous app | Move left | Turn left |
| Lower left | Next app | Move right | Turn down |
| Upper right | | Tap to rotate, hold to swap the held piece | Turn up |
| Lower right | Open selected app | Hard drop | Turn right |

In **Buttons**, a square fills and the buzzer plays a note while its corresponding physical button is held. Each button has its own note, which makes this a quick test of the buzzer.

**Tetris** shows a landing outline, the next three pieces (NXT) and the held piece (HLD). A landed piece can still slide for half a second. Combos and back-to-back four-line clears score extra.

**Snake** remembers two quick turns. On its title screen, the **upper right** button switches between solid walls and open edges, which keep separate records.

## Sound

The menus and games have sound effects, and some of them help. Freefall only has the menu sounds so far. In Lighthouse a heartbeat quickens as something you have noticed comes closer, and people answer the horn in their own voices, but false lights stay silent. In Panic the fuse ticks faster in its second half, each corner in **COPY!** has its own note, and **FLIP!** chirps when it is time to turn back.

Turn everything off with **Sound** in Settings. Games ignore the microphone while the buzzer sounds, because it would hear itself. MicStream is silent while the microphone is live, so listeners do not hear beeps.

## Settings and sleep

In **Settings**, either left button selects a row and the **lower right** button changes it. Settings and high scores survive a power loss.

After 30 seconds without a button press the screen dims. After two minutes (adjustable) the screen turns off and the board enters light sleep. Any button wakes it where you left off, and that press does nothing else. The board stays awake during tilt games, and while Synth is playing, and while Mouse or MicStream is open. Once Mouse has been used, only the screen turns off until the next reset, because Bluetooth stays loaded.

## MicStream

1. Select **MicStream** and press the **lower right** button. The OLED shows **PREVIEW** and a live waveform from the [built-in microphone](https://www.deneyapkart.org/en/docs/deneyap-kart). You can use the viewer without a phone.
2. On the iPhone, join **MicStream** in Wi-Fi settings with the password `mic12345`. If your iPhone remembers a different key, tap the info button next to MicStream, choose **Forget This Network**, then join again. Stay connected if iOS reports no internet.
3. Open [http://192.168.4.1](http://192.168.4.1) in Safari and tap **Listen**. The OLED changes to **LIVE**. Keep the tab visible and use headphones to avoid feedback. **Stop** ends playback and returns the board to preview.

![Simulated OLED preview](docs/micstream.png)

| Board control | Action |
| --- | --- |
| **Upper right** | Cycle the volume through 8×, 16×, 32× and 4×. Speech across a desk suits 8×. |
| **Lower right** | Mute or unmute. **MUTED** stops mic capture while keeping the connection. On an error, it retries setup. |
| **Both left** | Hold to leave. This shuts down the microphone and hotspot. |

The page and audio stay on the board's local Wi-Fi network. The firmware embeds [the player](web/mic.html) and streams 16 kHz, 16-bit mono PCM in 40 ms WebSocket messages. The firmware puts the samples in order (the ESP32 delivers each pair reversed), removes the microphone's offset and low rumble, and rounds off loud peaks. Up to 440 ms of audio waits on the board if Wi-Fi stalls. The player adds a quarter second of delay, or up to 0.8 seconds on a poor connection, to avoid gaps. Nothing is recorded.

The simple password is shared by every board running this build. Anyone nearby with the key can be the one connected listener. Exit MicStream when finished.

MicStream limits Wi-Fi transmit power to 5 dBm and runs the CPU at 80 MHz while open to reduce battery load. Keep the phone nearby. The web server starts after the phone joins and gets an IP address, with a short timeout for a reused address.

If the board restarts during MicStream, the OLED can show the reset reason and last stage. **Brownout** indicates a supply voltage dip. Check with USB power and a charged battery. For **Panic** or **Watchdog**, note both lines and capture the serial output at 115200 baud. Press the **lower right** button for the menu. A complete loss of power can clear the report.

## Tilt games

Freefall, Lighthouse, Panic and Grav Maze need a resting position. Open one with the **lower right** button, then hold the board still for half a second. The **lower left** button sets a new neutral position on the title and pause screens.

Lighthouse only follows turning, so any comfortable angle will do. For the others, hold the board roughly level and check the dot in the square before starting. When you lower the right edge, the dot should move right. If the display is mounted at another angle, tap the **upper left** button on the title or pause screen to rotate the controls in quarter turns. These games share the saved rotation.

If the sensor stops responding, play pauses. Tap the **lower left** button to retry, hold still, then press the **lower right** button.

### Freefall

You fall down a well full of monsters with guns in your boots. Shooting slows the fall, landing on a monster reloads, and every kill before you touch the ground adds to the combo.

![Simulated Freefall screens](docs/freefall.png)

| Control | Action |
| --- | --- |
| **Tilt**, or **upper left / lower left** | Steer left and right |
| **Either right button**, in the air | Shoot down. Hold to keep shooting. |
| **Either right button**, standing | Jump. Tap for a hop, hold to go higher. |
| **Left buttons**, then **lower right** | Choose an upgrade between levels |

- The bar above your head is the shots you have left. Any landing refills them.
- A combo of four or more pays out gems when you land. The line under the hearts fills with gems, and a full one mends a heart.
- White bricks break when shot. The ones with a diamond hold gems.
- Do not stand around. After six seconds without getting deeper, a ghost comes for you.

There are four areas of three levels, then the boss. Each level is put together differently every time, and after each one you pick one of three upgrades: a new gun, or something that lasts for the rest of the run. A whole run takes six minutes or more. After a win, **lower right** sends you down again with everything you own, against tougher monsters. The best score is saved.

| What you meet | What to do |
| --- | --- |
| Grubs, bats and jellyfish | Shoot them or land on them |
| Spinning spikes | Shoot them. Landing on them hurts. |
| Shells | Land on them. Bullets bounce off, but the laser and blasts get through. |
| Snouts in the wall | They spit at you. Shoot or land on them. |
| Wasps | They hold still and shiver, then charge. Move aside, then strike. |
| Flames from the wall | They flicker before they burn. Keep to the other side. |
| Cracked ledges | They give way soon after you land |
| The Maw | It only feels shots down its open throat. When it gapes and trembles, shoot to climb to the top of the screen. Keep out of the marked columns. |

### Lighthouse

You row a small boat over a moonlit sea, seen from inside it. Turning the board turns your head, all the way round to the stern. Find the people in the water, bring them aboard, and take them back to the lighthouse.

![Simulated Lighthouse screens](docs/lighthouse.png)

| Control | Action |
| --- | --- |
| **Upper left / upper right** | Pull that oar forward. Hold both to go straight. One alone turns the boat the other way. |
| **Lower left / lower right** | Pull that oar back. One forward and one back spins the boat in place. |
| **Turn the board** | Look around. The boat keeps its course. It works with the board flat, upright or in between. |
| **Both right**, or blow or shout into the microphone | Sound the horn. People call back and appear on the compass. Creatures hear it too. |
| **Lower left** on the pause screen | Look straight ahead again |

Holding a button rows steadily. Tapping again as the blade swings back pulls a third harder.

- The boat has three seats. Slow down beside someone to take them aboard. A full boat is slower, but passengers point at trouble long before you would notice it.
- People wave, and now and then strike a light. From far away, look for the flash.
- The strip at the top is a compass: a house for the lighthouse, figures for people you have seen or heard, arrows for what is behind you. The small triangle under it is your bow.
- From the second night, the bar at the top right is how long the people in the water can hold on. Everyone you bring home gives the rest more time. When it is empty they go under one by one, the farthest first.
- Three hard hits sink the boat. Planks floating under a small flag mend one. If something bites while you carry passengers, it takes one of them instead.

There are eight nights, and each one adds something new. Bring home enough people to open the next night. Stay at the dock for four seconds to end a night once you have enough. The three stars are for passing, for saving everyone, and for doing so without damage. There are 32 people to rescue across the story. **Endless**, on the title screen after night 4, counts how many you save before you sink or time runs out.

| What you meet | What to do |
| --- | --- |
| Two eyes in the dark | They only swim while you look away. Stare until they dive. Looking away too early makes them lunge. |
| Somebody who does not wave or answer the horn | Keep away, or stare from close by until it shows itself |
| Fog | Sound the horn and follow the voices. The tower's beam opens the fog for a moment every nine seconds. |
| Arms standing in the water | Oars and the horn wake them. Row, then glide past. If one rises, keep off the ring of foam. It lands where you are heading, so brake or turn. |
| A big wave | Meet it with the bow or the stern |
| The Eye | Stare at it until it is wide open, then sound the horn. Too early only wastes the blast. |

### Panic

A command appears, and you have a few seconds to do it before the fuse burns down. Four misses end the game. It speeds up every four points, gets trickier at 8 and 20, and gives back a lost life every 12.

| Command | What to do |
| --- | --- |
| **CATCH** / **DODGE** | Tilt to get under the egg, or out from under the rocks |
| **WHACK** | Press the button on the mole's side and height. Leave bombs alone. |
| **FIND!** | Press the button that matches the odd face |
| **COPY!** | Watch the corners light up, then repeat them |
| **PUMP!** | Alternate left and right buttons |
| **STOP!** | Press any button when the lift is level with the arrows |
| **SHAKE** | Shake the board |
| **STILL** | Do not move or press anything, whatever it says |
| **BLOW!** | Blow into the microphone. Shouting works too. |
| **FLIP!** | Turn the board face down, then face up again |
| **TURN!** | Rotate it like a steering wheel until the pointer reaches the mark, and hold |

The microphone only runs during play, and only its loudness is used.

### Gravity Maze

Tilt to roll the marble. Hold the **lower right** button to brake. Collect three diamonds to open the checkered finish. The circles marked with an X are pits. Falling costs three seconds and returns you to the last diamond you collected.

Clear eight courses, earning one medal for finishing, one for avoiding every pit, and one for beating or matching the par time. After a finish, the **lower right** button goes to the next course and the **upper right** button returns to the title, where the **lower right** button plays the same course again and the **upper right** button cycles through unlocked courses. Best times and unlocked courses survive a reset.

## Synth

A groovebox: drums, bass, chords and a lead, made on the board while you play. Everything stays on the beat and in key, so there are no wrong notes. Like the tilt games, it needs half a second of stillness on the title screen.

![Simulated Synth screens](docs/synth.png)

| Control | Action |
| --- | --- |
| **Upper right**, tap or hold | Lead melody. Tilt left or right to pick the note, shown by the keys at the top. |
| **Lower right**, hold | Wobble bass. Tilt left or right to change its speed. |
| **Both right**, hold, then let go | Build up, then drop. A longer hold makes a bigger build, up to two bars. |
| **Tip the far edge** down or up | Brighter or duller sound |
| **Shake** | Drum fill until the next bar |
| **Upper left**, tap | Next beat, including one without drums |
| **Upper left**, hold while playing the lead | Record. The notes repeat every two bars, and more can be added. Hold without playing to erase. |
| **Lower left**, tap | Next vibe: NEON, ACID, MIDNIGHT, LOFI, ARCADE or DUBSTEP |
| **Lower left**, hold | Edit your own beat |

Each vibe has its own tempo, chords, instruments and picture. The shape in the middle is the actual sound wave. The ring around it is the beat: blocks are kicks, crosses are snares, specks are hats, and the outer dots are your recording. The recording is lost when you restart or leave.

If Sound is off in Settings, Synth runs silently.

### Your own beat

Hold the **lower left** button while playing to open the beat editor. The song keeps going, with everything but the drums turned down. The first time, it starts from a copy of the beat that was playing, so pick **NO DRUMS** first for an empty one.

The big ring is the drum you are editing, with one place for each of the 16 steps, clockwise from the top. The small rings are the other drums, and the lines below show the whole beat.

| Button | Action |
| --- | --- |
| **Upper left / lower left** | Move one step back or forward. Hold to run along. |
| **Lower right**, tap | Add or remove a hit |
| **Lower right**, hold | Clear this drum |
| **Upper right**, tap | Next drum: kick, snare, hat, open hat, hat roll |
| **Upper right**, hold | Done |

Kicks and snares on the four beats, marked with squares, are louder than those between them. The beat is saved as **MY BEAT**, comes after **NO DRUMS** when you tap through the beats, and survives a power loss. There is room for one. The built-in beats never change.

## Bluetooth mouse

1. Select **Mouse** and press the **lower right** button. Release the buttons and leave the board still on a desk until the calibration bar disappears. Movement restarts the measurement.
2. In the computer's Bluetooth settings, pair with **Air Mouse**. The OLED shows **Connected** when the computer is ready for mouse reports. **Securing** means it has connected but the encrypted link is not ready yet.
3. Hold the board roughly level, component side up. Turn it left or right to move horizontally. Tip the far edge up or down to move vertically. Stop rotating to stop the pointer.

| Button | Mouse action |
| --- | --- |
| Upper right | Left click. Hold while moving to drag. |
| Lower right | Right click. Hold for a sustained press. |
| Upper left | Tap to cycle through medium, fast, and slow. If vertical movement is reversed or responds to sideways tilt, hold for 0.7 seconds and release to cycle the pitch axis. |
| Lower left | Tap to recalibrate or retry a gyro error. Hold for at least 0.7 seconds to reposition the board without moving the pointer. |
| Both left | Hold to disconnect and return to the launcher. |

Mouse uses the [Deneyap Kart's built-in LSM6DSM](https://magaza.deneyapkart.org/en/product/detail/deneyap-kart) on the OLED bus. It measures the resting offset over 104 samples, filters small movements, and increases sensitivity for faster turns. The default pitch axis is −Y on the physical sensor. Speed and axis selections last until reset. The Bluetooth battery indicator is fixed at 100% for USB power.

The board advertises only while Mouse is open. If pairing fails after a reset, forget **Air Mouse** on the computer and pair again.

## Build and upload

Run `pio run` from this folder to check the build. With the board connected over USB, run `pio run -t upload` to flash it.

Run the host tests after building once. They need a C++ compiler and Node.js, but no board.

```sh
tests/run.sh
```

They cover the game rules, motion, audio, synth and web player. [firmware.cpp](tests/firmware.cpp) also runs the real firmware against simulated buttons, OLED, motion sensor and sleep, with the Wi-Fi and Bluetooth code replaced. Pass a folder, such as `tests/run.sh .pio/shots`, to save the simulated screens as PBM images and the synth as WAV files.

## Add an app

Create a `.cpp` file in [src/apps](src/apps) that includes [App.h](include/App.h). Define an `extern const App` with a menu name of up to ten characters, a 16×16 icon from [Icons.h](include/Icons.h), and callbacks for opening, updating, and drawing. Declare it and add its address to the `apps` array in [Launcher.cpp](src/Launcher.cpp).

The update callback receives the shared debounced buttons and the current time in milliseconds. Keep it nonblocking so the firmware can continue polling input. Draw into the supplied display buffer. The main loop clears it first, then [Screen](src/Screen.cpp) sends only the bytes that changed. [Ui.h](include/Ui.h) has shared drawing helpers and [Store.h](include/Store.h) saves small values.

The optional trailing fields in `App` add cleanup, pausing, skipping unchanged frames, and staying awake. Games should use [GameFlow](include/GameFlow.h), so their title, pause and result screens work like the others. Play effects with [Sound.h](include/Sound.h).
