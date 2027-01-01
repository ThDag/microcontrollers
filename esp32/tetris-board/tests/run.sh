#!/bin/sh
# Builds and runs every host test. Run `pio run` once first to fetch libraries.
# Usage: tests/run.sh [folder for simulator screenshots and synth recordings]
cd "$(dirname "$0")/.." || exit 1
out=.pio/tests
libs=.pio/libdeps/deneyapkart
gfx="$libs/Adafruit GFX Library/src"
oled="$libs/Adafruit SSD1306"
mkdir -p "$out" ${1:+"$1"}
export out gfx oled
shots=$1
jobs=$(getconf _NPROCESSORS_ONLN)

# Compile each file separately so the work spreads across processor cores.
rm -f "$out"/*.o
{
  ls src/*.cpp src/apps/*.cpp | grep -v -e MicNetwork.cpp -e BluetoothMouse.cpp
  echo tests/firmware.cpp
  echo "$gfx/Adafruit_GFX.cpp"
  echo "$oled/Adafruit_SSD1306.cpp"
} | tr '\n' '\0' | xargs -0 -P "$jobs" -n 1 sh -c '
  c++ -std=gnu++11 -O1 -g -w -fsanitize=address,undefined -fno-sanitize-recover=undefined -DARDUINO=200 -DESP32 \
    -Itests/sim -Iinclude -I"$gfx" -I"$oled" -c "$1" \
    -o "$out/obj_$(echo "$1" | tr "/ " "__").o"' sh || exit 1

pids=
start() { "$@" & pids="$pids $!"; }
simulator() {
  c++ -fsanitize=address,undefined -fno-sanitize-recover=undefined "$out"/*.o -o "$out/firmware" && "$out/firmware" "$@"
}
host() {
  name=$1; shift
  c++ -std=c++11 -O1 -Wall -Wextra -Iinclude "tests/$name.cpp" "$@" -o "$out/$name" &&
    "$out/$name" ${shots:+"$shots"}
}
start simulator "$@"
start host game_logic src/Tetris.cpp src/Snake.cpp src/GameFlow.cpp
start host freefall src/Freefall.cpp -O2 -pthread
start host panic src/Panic.cpp
start host lighthouse src/Lighthouse.cpp
start host tilt_games src/GravityMaze.cpp
start host synth src/Synth.cpp
start host mouse_motion
start host mic_audio
start node tests/mic_player.cjs

failed=0
for pid in $pids; do wait "$pid" || failed=1; done
[ $failed = 0 ] && echo "All tests passed" || echo "Some tests FAILED"
exit $failed
