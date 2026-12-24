// Runs the whole firmware against a simulated board: four buttons, an SSD1306
// that decodes the real I2C traffic, an LSM6DSM, flash, and light sleep.
// Pass a folder to save the screens as PBM images.
#include <Arduino.h>
#include <Preferences.h>
#include <SPI.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <esp_sleep.h>
#include "../include/BluetoothMouse.h"
#include "../include/MicNetwork.h"
#undef NDEBUG
#include <cassert>

void setup();
void loop();

SerialPort Serial;
TwoWire Wire;
SPIClass SPI;
std::map<std::string, uint32_t> flash;

namespace {
uint64_t clockUs = 1000000;
bool down[40];
bool bluetooth = false;
int naps = 0;
uint32_t wakeAt = 0;
int wakePin = 0;
uint32_t seed = 12345;
float tiltX = 0, tiltY = 0; // g on the controller's axes
uint32_t busBytes = 0;
uint32_t longestLoopUs = 0;
bool panelFails = false;
const char *shots = nullptr;

struct Panel {
  uint8_t ram[1024];
  int column = 0, page = 0, c0 = 0, c1 = 127, p0 = 0, p1 = 7;
  int contrast = -1;
  bool on = false;
  std::vector<uint8_t> pending;

  void command(uint8_t byte) {
    pending.push_back(byte);
    const uint8_t op = pending[0];
    const size_t need = op == 0x21 || op == 0x22 ? 3
        : op == 0x20 || op == 0x81 || op == 0x8D || op == 0xA8 || op == 0xD3 ||
          op == 0xD5 || op == 0xD9 || op == 0xDA || op == 0xDB ? 2 : 1;
    if (pending.size() < need)
      return;
    if (op == 0x21) { column = c0 = pending[1]; c1 = pending[2]; }
    if (op == 0x22) { page = p0 = pending[1]; p1 = pending[2]; }
    if (op == 0x81) contrast = pending[1];
    if (op == 0xAE) on = false;
    if (op == 0xAF) on = true;
    pending.clear();
  }
  void data(uint8_t byte) {
    ram[(page & 7) * 128 + column] = byte;
    if (++column > c1) {
      column = c0;
      if (++page > p1) page = p0;
    }
  }
  // Undo Adafruit_GFX rotation 3 to read the screen upright.
  bool lit(int x, int y) const {
    const int row = 63 - x;
    return ram[row / 8 * 128 + y] >> (row % 8) & 1;
  }
} panel;

void chargeBus(size_t bytes) {
  busBytes += bytes;
  clockUs += (bytes + 1) * 9 * 1000000ull / Wire.clock + 20;
}

int imuRegister = 0;
void imuRead(uint8_t *data, size_t n) {
  uint8_t regs[128] = {};
  regs[0x0F] = 0x6A;
  regs[0x1E] = 3;
  auto put = [&](int reg, float value) {
    const int16_t raw = lroundf(value);
    regs[reg] = raw & 255;
    regs[reg + 1] = raw >> 8;
  };
  // Inverse of BoardGyro::toControllerFrame for a sensor at rest.
  const float ax = -tiltX, ay = tiltY, az = sqrtf(1 - tiltX * tiltX - tiltY * tiltY);
  put(0x28, -ay / 0.000061f);
  put(0x2A, ax / 0.000061f);
  put(0x2C, az / 0.000061f);
  for (size_t i = 0; i < n; ++i)
    data[i] = regs[(imuRegister + i) & 127];
}

void run(uint32_t ms) {
  const uint64_t end = clockUs + ms * 1000ull;
  while (clockUs < end) {
    const uint64_t began = clockUs;
    clockUs += 60; // a loop is never free
    loop();
    if (panel.on)
      longestLoopUs = max<uint32_t>(longestLoopUs, clockUs - began);
  }
}

void press(int pin, uint32_t ms = 60) {
  down[pin] = true;
  run(ms);
  down[pin] = false;
  run(60);
}

void home(int a = D6, int b = D8) {
  down[a] = down[b] = true;
  run(900);
  down[a] = down[b] = false;
  run(300);
}

std::string screenText() { // coarse fingerprint for comparing screens
  return std::string(reinterpret_cast<char *>(panel.ram), sizeof(panel.ram));
}

int litPixels() {
  int n = 0;
  for (int y = 0; y < 128; ++y)
    for (int x = 0; x < 64; ++x)
      n += panel.lit(x, y);
  return n;
}

void shot(const char *name) {
  if (!shots)
    return;
  const std::string path = std::string(shots) + "/" + name + ".pbm";
  FILE *f = fopen(path.c_str(), "w");
  assert(f);
  fprintf(f, "P1\n64 128\n");
  for (int y = 0; y < 128; ++y) {
    for (int x = 0; x < 64; ++x)
      fputc(panel.lit(x, y) ? '1' : '0', f);
    fputc('\n', f);
  }
  fclose(f);
}
}

// ---- Board ----
uint32_t millis() { return clockUs / 1000; }
void delay(uint32_t ms) { clockUs += ms * 1000ull; }
int digitalRead(int pin) { return down[pin] ? LOW : HIGH; }
uint32_t esp_random() { return seed = seed * 1664525u + 1013904223u; }
bool btStarted() { return bluetooth; }
int esp_light_sleep_start() {
  ++naps;
  if (wakeAt > millis())
    clockUs = wakeAt * 1000ull;
  else
    clockUs += 1000000;
  if (wakeAt)
    down[wakePin] = true;
  return ESP_OK;
}

uint8_t TwoWire::endTransmission(bool) {
  chargeBus(out.size());
  if (address == 0x3C) {
    if (panelFails)
      return 2;
    for (size_t i = 1; i < out.size(); ++i)
      out[0] == 0x40 ? panel.data(out[i]) : panel.command(out[i]);
    return 0;
  }
  if (address != 0x6A)
    return 2;
  if (!out.empty())
    imuRegister = out[0];
  return 0;
}
size_t TwoWire::requestFrom(uint8_t, size_t n, bool) {
  chargeBus(n);
  in.resize(n);
  imuRead(in.data(), n);
  return n;
}
size_t TwoWire::readBytes(uint8_t *data, size_t n) {
  memcpy(data, in.data(), n);
  return n;
}

int i2s_read(int, void *data, size_t size, size_t *count, int) {
  static uint32_t last = 0;
  static float phase = 0;
  *count = 0;
  if (millis() - last < 40)
    return ESP_OK;
  last = millis();
  auto *samples = static_cast<int16_t *>(data);
  for (size_t i = 0; i < size / 2; ++i, phase += 0.11f)
    samples[i] = 6000 * sinf(phase) * sinf(phase / 9);
  *count = size;
  return ESP_OK;
}

// ---- Radios, replaced at their interfaces ----
namespace MicNetwork {
bool open = false;
const char *takeReset(const char *&) { return nullptr; }
bool begin() { return open = true; }
bool service() { return true; }
void stop() { open = false; }
const char *password() { return "mic12345"; }
bool listening() { return false; }
void setMuted(bool) {}
void publish(const MicAudio::Frame &) {}
void notifyMuted() {}
}
namespace BluetoothMouse {
void open() { bluetooth = true; }
bool ready() { return false; }
void send(uint8_t, MouseDelta) {}
void close() {}
}

int main(int argc, char **argv) {
  if (argc > 1)
    shots = argv[1];
  for (size_t i = 0; i < sizeof(panel.ram); ++i)
    panel.ram[i] = i * 37; // a panel powers up with noise in its memory
  setup();
  run(400);
  shot("launcher");
  const std::string menu = screenText();
  assert(panel.on && panel.contrast == 207);
  assert(litPixels() > 300 && litPixels() < 3000);

  // An unchanged screen puts nothing on the bus.
  busBytes = 0;
  run(500);
  assert(busBytes == 0);

  // A dropped transfer is repaired by the next frame.
  panelFails = true;
  press(D8);
  run(300);
  panelFails = false;
  run(300);
  press(D6);
  run(300);
  assert(screenText() == menu);

  // Tetris: title, play, pause, resume, top out, record saved.
  press(D4);
  run(100);
  shot("tetris-title");
  press(D4);
  run(100);
  const int moves[] = {3, -3, 1, -1, 4, -4, 2, 0, -2, 4, -3};
  for (int m : moves) {
    for (int i = 0; i < abs(m); ++i)
      press(m < 0 ? D6 : D8, 30);
    press(D4, 30);
  }
  press(D1, 400); // hold to swap
  run(300);
  shot("tetris");
  down[D6] = down[D8] = true;
  run(450);
  shot("menu-hold");
  down[D6] = down[D8] = false;
  run(200);
  shot("paused");
  const std::string frozen = screenText();
  run(5000);
  assert(screenText() == frozen);
  press(D4);
  run(1500);
  assert(screenText() != frozen);
  for (int i = 0; i < 30 && !flash.count("board/tetris"); ++i)
    press(D4, 30);
  assert(flash["board/tetris"] > 0);
  run(700);
  shot("tetris-result");
  home();
  assert(screenText() == menu);

  // Snake: a quick double turn is honored, and a crash saves the record.
  press(D8);
  press(D4);
  run(100);
  shot("snake-title");
  press(D1);
  assert(flash["board/snakeWrap"] == 1);
  press(D1);
  assert(flash["board/snakeWrap"] == 0);
  press(D4);
  run(500);
  shot("snake");
  run(6000);
  shot("snake-result");
  home();

  // Maze: calibrates from the motion sensor, then the marble follows a tilt.
  press(D8);
  press(D4);
  run(800);
  shot("maze-title");
  press(D4);
  run(200);
  shot("maze");
  const std::string still = screenText();
  tiltX = 0.3f;
  run(600);
  assert(screenText() != still);
  tiltX = 0;
  home();

  press(D8);
  press(D4);
  run(800);
  press(D4);
  longestLoopUs = 0;
  run(1500);
  shot("jetpack");
  // Bus time between two button readings while the whole screen scrolls.
  printf("Longest wait on the bus: %.1f ms\n", longestLoopUs / 1000.0);
  assert(longestLoopUs < 5000);
  home();

  // A quick tap during the busiest animation still registers.
  press(D4);
  run(800);
  press(D4);
  run(500);
  int seen = 0;
  for (int i = 0; i < 20; ++i) {
    const std::string before = screenText();
    press(D1, 12); // pause
    run(40);
    const std::string a = screenText();
    run(200);
    const std::string b = screenText();
    seen += a == b;
    press(D1, 40); // restart
    run(100);
  }
  assert(seen == 20);
  home();

  press(D6);
  press(D6);
  press(D6);
  press(D6);
  // Wrapped from Jetpack back to Tetris, Settings.
  run(300);
  shot("settings-icon");
  press(D4);
  run(100);
  shot("settings");
  press(D4);
  run(100);
  assert(flash["board/bright"] == 3 && panel.contrast == 255);
  home();

  press(D6);
  press(D4);
  run(100);
  shot("buttons");
  home();
  press(D6);
  press(D4);
  run(300);
  assert(MicNetwork::open);
  run(200000); // never sleeps while streaming
  assert(panel.on && naps == 0);
  shot("mic");
  home();
  assert(!MicNetwork::open);

  // Dims, sleeps, and the waking press only wakes.
  const std::string beforeSleep = screenText();
  run(40000);
  assert(panel.contrast == 1 && panel.on);
  wakeAt = millis() + 600000;
  wakePin = D4;
  run(90000);
  run(50); // the nap skipped ahead to the button press
  assert(naps > 0 && panel.on);
  wakeAt = 0;
  down[D4] = false;
  run(300);
  assert(panel.contrast == 255 && screenText() == beforeSleep);

  // With Bluetooth up, only the screen turns off.
  press(D6);
  press(D4);
  run(2000);
  shot("mouse");
  home(D1, D4);
  naps = 0;
  run(130000);
  assert(!panel.on && naps == 0);
  press(D8, 200);
  assert(panel.on);

  puts("Firmware simulation passed");
}
