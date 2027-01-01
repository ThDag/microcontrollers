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
#include "../include/Sound.h"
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
int buzzerPin = -1;
uint32_t buzzerHz = 0;
uint64_t buzzerSince = 0;
uint32_t longestNoteMs = 0; // a note still on after its tune would be a hang
std::map<uint32_t, int> notesHeard;

void buzz(uint32_t hz) {
  if (buzzerHz)
    longestNoteMs = max<uint32_t>(longestNoteMs, (clockUs - buzzerSince) / 1000);
  buzzerHz = hz;
  buzzerSince = clockUs;
  if (hz)
    ++notesHeard[hz];
}
constexpr uint32_t HornNote = 247;
float tiltX = 0, tiltY = 0; // g on the controller's axes
float turnRate = 0;         // degrees per second to the right, lying flat
uint32_t busBytes = 0;
uint32_t longestLoopUs = 0;
bool panelFails = false;
float micVolume = 0;
float worstStep = 0; // largest jump between published samples
int published = 0;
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
  put(0x26, -turnRate / 0.0175f);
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

// The same gesture has to leave every app.
void home() {
  down[D6] = down[D8] = true;
  run(900);
  down[D6] = down[D8] = false;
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
uint32_t ledcSetup(uint8_t, uint32_t hz, uint8_t) { return hz; }
void ledcAttachPin(uint8_t pin, uint8_t) { buzzerPin = pin; }
void ledcWrite(uint8_t, uint32_t duty) { if (!duty) buzz(0); }
uint32_t ledcWriteTone(uint8_t, uint32_t hz) { buzz(hz); return hz; }
int digitalRead(int pin) { return down[pin] ? LOW : HIGH; }
uint32_t esp_random() { return seed = seed * 1664525u + 1013904223u; }
bool btStarted() { return bluetooth; }
int esp_light_sleep_start() {
  assert(buzzerHz == 0 && clockUs - buzzerSince >= 10000); // or the coil stays powered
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
  static uint64_t taken = 0;
  const uint64_t made = clockUs * 16 / 1000;
  if (made - taken > 2560)
    taken = made - 2560; // older audio was overwritten
  const size_t n = min<uint64_t>(size / 2, made - taken) & ~1;
  auto *samples = static_cast<int16_t *>(data);
  // The buzzer sits right next to the microphone.
  const float volume = buzzerHz ? max(micVolume, 9000.f) : micVolume;
  for (size_t i = 0; i < n; ++i) // the ESP32 swaps each pair
    samples[i ^ 1] = -600 + volume * sinf((taken + i) % 160 * 0.0392699f * 5);
  taken += n;
  *count = n * 2;
  return ESP_OK;
}

// Only one user at a time. Sound for the buzzer plays from a buffer that must not run dry.
i2s_config_t i2s;
bool i2sOpen = false, speakerOn = false;
uint64_t streamStart = 0, streamed = 0; // frames
int ranDry = 0;
std::vector<int16_t> heardAudio;
int i2s_driver_install(int, const i2s_config_t *config, int, void *) {
  assert(!i2sOpen);
  i2sOpen = true;
  i2s = *config;
  streamed = 0;
  return ESP_OK;
}
int i2s_driver_uninstall(int) {
  assert(i2sOpen);
  i2sOpen = speakerOn = false;
  return ESP_OK;
}
int i2s_set_pin(int, const i2s_pin_config_t *pins) {
  if (i2s.mode & I2S_MODE_TX) {
    assert(pins->data_out_num == D0);
    speakerOn = true;
  }
  return ESP_OK;
}
int i2s_write(int, const void *data, size_t size, size_t *count, int wait) {
  assert(speakerOn && wait == 0);
  if (!streamed)
    streamStart = clockUs;
  uint64_t played = (clockUs - streamStart) * i2s.sample_rate / 1000000;
  if (played > streamed) {
    ++ranDry;
    streamed = played;
  }
  const size_t room = i2s.dma_buf_count * i2s.dma_buf_len - (streamed - played);
  const size_t frames = min(size / 4, room);
  for (size_t i = 0; i < frames; ++i)
    heardAudio.push_back(static_cast<const int16_t *>(data)[i * 2]);
  streamed += frames;
  *count = frames * 4;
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
void publish(const MicAudio::Frame &frame) {
  static int previous = 0;
  for (int sample : frame.samples) {
    if (published > 5)
      worstStep = max(worstStep, fabsf(sample - previous));
    previous = sample;
  }
  ++published;
}
void notifyMuted() {}
}
namespace BluetoothMouse {
void open() { bluetooth = true; }
bool linked() { return false; }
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
  assert(notesHeard.size() == 4 && buzzerHz == 0); // the startup tune, then silence
  shot("launcher");
  const std::string firstMenu = screenText();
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
  assert(screenText() == firstMenu);

  // Freefall: fall, steer both ways, fire, pause, and in the end hit the ground.
  press(D4);
  run(800);
  shot("freefall-title");
  press(D4);
  run(600);
  shot("freefall-start");
  longestLoopUs = 0;
  for (int i = 0; i < 24; ++i) {
    tiltX = i % 8 < 4 ? 0.2f : -0.2f;
    down[D8] = i % 6 == 5; // the left buttons steer as well
    run(200);
    down[D8] = false;
    down[i % 2 ? D4 : D1] = true;
    run(260);
    char name[24];
    snprintf(name, sizeof(name), "freefall-%02d", i);
    shot(name);
    down[D4] = down[D1] = false;
    run(100);
  }
  tiltX = 0;
  printf("Longest wait on the bus in Freefall: %.1f ms\n", longestLoopUs / 1000.0);
  assert(longestLoopUs < 5000);
  down[D6] = down[D8] = true;
  run(450);
  down[D6] = down[D8] = false;
  run(200);
  shot("freefall-paused");
  const std::string held = screenText();
  run(3000);
  assert(screenText() == held);
  press(D4);
  run(300);
  assert(screenText() != held);
  for (int i = 0; i < 90 && !flash.count("tilt-games/ffScore"); ++i)
    run(1000); // whoever stops moving is found
  assert(flash["tilt-games/ffScore"] > 0 && flash["tilt-games/ffLevel"] == 0);
  run(1200);
  shot("freefall-result");
  press(D1); // back to the title
  run(300);
  assert(flash["tilt-games/ffScore"] > 0);
  home();
  assert(screenText() == firstMenu);
  press(D8);
  run(300);
  const std::string secondMenu = screenText();

  // Lighthouse: two pages to read, then row, look around, sound the horn and pause.
  press(D4);
  run(800);
  shot("lighthouse-title");
  press(D4);
  run(500);
  shot("lighthouse-oars");
  press(D4);
  run(2500);
  shot("lighthouse-story");
  press(D4);
  run(300);
  shot("lighthouse-start");
  longestLoopUs = 0;
  down[D6] = down[D1] = true;
  run(3500);
  down[D6] = down[D1] = false;
  shot("lighthouse-row");
  turnRate = 35;
  run(900);
  turnRate = 0;
  shot("lighthouse-look");
  assert(notesHeard[262] && !notesHeard[HornNote]); // oars must not set off the horn
  down[D1] = down[D4] = true; // both right buttons
  run(500);
  shot("lighthouse-horn");
  assert(notesHeard[HornNote] == 1);
  down[D1] = down[D4] = false;
  run(6000);
  const std::string beforeBlast = screenText();
  micVolume = 6000;
  run(400);
  micVolume = 0;
  shot("lighthouse-blow");
  assert(screenText() != beforeBlast);
  run(600);
  assert(notesHeard[HornNote] == 2);
  printf("Longest wait on the bus in Lighthouse: %.1f ms\n", longestLoopUs / 1000.0);
  assert(longestLoopUs < 5000);
  down[D6] = down[D8] = true;
  run(450);
  down[D6] = down[D8] = false;
  run(200);
  shot("lighthouse-paused");
  const std::string calm = screenText();
  run(3000);
  assert(screenText() == calm);
  press(D4);
  run(500);
  assert(screenText() != calm);
  home();
  assert(screenText() == secondMenu);

  // With two nights cleared, the third is offered. Drifting there gets you eaten.
  flash["tilt-games/lh0"] = 3 | 7 << 8;
  flash["tilt-games/lh1"] = 1 | 3 << 8;
  press(D4);
  run(800);
  shot("lighthouse-third");
  press(D4);
  run(500);
  press(D4);
  down[D6] = down[D1] = true;
  run(3500);
  down[D6] = down[D1] = false;
  std::string last;
  notesHeard.clear();
  for (int i = 0; i < 150; ++i) { // the result is the first picture to stay still
    run(1000);
    const std::string next = screenText();
    if (next == last)
      break;
    last = next;
    assert(i < 149);
  }
  shot("lighthouse-sunk");
  // Nobody blew the horn, so nobody may answer. The microphone must not take
  // the sound of a bite for a blast.
  assert(notesHeard[208] && !notesHeard[HornNote]);
  for (int who = 7; who <= 10; ++who)
    assert(!notesHeard[1400 + who * 173 % 900]);
  assert(flash["tilt-games/lh1"] == (1 | 3 << 8) && !flash.count("tilt-games/lh2"));
  home();
  press(D8);
  run(300);
  const std::string panicMenu = screenText();

  // Panic: play until all twelve commands have been on screen, tilting,
  // shaking and blowing along, then leave with the usual gesture.
  press(D4);
  run(800);
  shot("panic-title");
  press(D4);
  run(500);
  shot("panic-ready");
  longestLoopUs = 0;
  for (int i = 0; i < 90; ++i) {
    tiltX = i % 9 < 3 ? 0.25f : i % 9 < 6 ? -0.25f : 0;
    micVolume = i % 2 ? 6000 : 10;
    run(430);
    char name[24];
    snprintf(name, sizeof(name), "panic-%02d", i);
    shot(name);
    press(i % 2 ? D8 : D6, 30);
    if (flash.count("tilt-games/panic"))
      flash["tilt-games/panic"] = 1;
    if (i % 5 == 0)
      press(D4, 30);
  }
  // Bus time between two button readings while the screen is changing.
  printf("Longest wait on the bus: %.1f ms\n", longestLoopUs / 1000.0);
  assert(longestLoopUs < 5000);
  tiltX = micVolume = 0;
  home();
  assert(screenText() == panicMenu);
  press(D8);
  run(300);
  const std::string menu = screenText();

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

  // Synth: play every vibe, then wobble, record, build up, drop and shake.
  press(D8);
  run(300);
  shot("synth-icon");
  press(D4);
  run(800);
  shot("synth-title");
  longestLoopUs = 0;
  press(D4);
  for (int v = 0; v < 6; ++v) {
    run(1500);
    down[D1] = true;
    for (int i = 0; i < 6; ++i) {
      tiltX = 0.25f * sinf(i);
      run(310);
      char name[24];
      snprintf(name, sizeof(name), "synth-%d-%d", v, i);
      shot(name);
    }
    down[D1] = false;
    press(D8);
  }
  assert(speakerOn && heardAudio.size() > 24000 * 18);
  int peak = 0;
  for (int s : heardAudio)
    peak = max(peak, abs(s));
  assert(peak > 20000);
  press(D6);
  shot("synth-beat");
  down[D6] = true;
  run(600);
  down[D1] = true;
  run(900);
  shot("synth-record");
  down[D6] = false;
  run(200);
  down[D1] = false;
  down[D4] = true;
  run(700);
  shot("synth-wub");
  down[D1] = true;
  run(1500);
  shot("synth-build");
  run(2600);
  shot("synth-full");
  down[D1] = down[D4] = false;
  run(70);
  shot("synth-breath");
  for (int i = 0; i < 9; ++i) {
    run(130);
    char name[24];
    snprintf(name, sizeof(name), "synth-drop-%d", i);
    shot(name);
  }
  // Make a beat: hold the vibe button, change some steps, and find it saved.
  // Only looking at the copy it starts with makes no beat.
  run(1500);
  press(D8, 500);
  run(400);
  press(D1, 700);
  shot("editor-unchanged");
  assert(!flash.count("board/beatA") && !flash.count("board/beatB"));
  press(D8, 500);
  run(400);
  shot("editor");
  press(D4); // takes away the kick on the first step
  press(D8);
  press(D8);
  press(D8);
  press(D4);
  run(300);
  shot("editor-kick");
  press(D1);
  press(D1);
  press(D1);
  run(80);
  shot("editor-moving");
  press(D4);
  run(500);
  shot("editor-open");
  press(D1);
  press(D8, 700); // runs along
  press(D4, 1000); // held: wipes the row
  shot("editor-cleared");
  down[D6] = down[D8] = true; // pausing comes back to the editor
  run(450);
  down[D6] = down[D8] = false;
  run(300);
  assert(!speakerOn && flash["board/beatA"]);
  press(D4);
  run(500);
  shot("editor-again");
  press(D1, 700);
  shot("editor-done");
  const uint16_t kicks = flash["board/beatA"], opens = flash["board/beatB"] >> 16;
  assert(!(kicks & 1) && (kicks & 8) && (opens & 8));
  assert(flash["board/beatC"] == 0);
  printf("Longest wait on the bus in Synth: %.1f ms\n", longestLoopUs / 1000.0);
  assert(longestLoopUs < 5000 && ranDry == 0);
  down[D6] = down[D8] = true; // pausing hands the buzzer back
  run(450);
  down[D6] = down[D8] = false;
  run(300);
  shot("synth-paused");
  assert(!speakerOn && buzzerHz == 0);
  press(D4);
  run(300);
  assert(speakerOn);
  home();
  assert(!i2sOpen);

  press(D8);
  press(D8);
  press(D8);
  run(300);
  shot("buttons-icon");
  press(D8);
  run(300);
  shot("settings-icon");
  press(D4);
  run(100);
  shot("settings");
  press(D4);
  run(100);
  assert(flash["board/bright"] == 3 && panel.contrast == 255);
  // With sound off, nothing in the menus or a game makes a noise.
  press(D8);
  press(D8);
  press(D4);
  shot("settings-sound");
  assert(flash["board/sound"] == 0);
  notesHeard.clear();
  press(D8);
  home();
  press(D8, 30);
  press(D6, 30);
  press(D4);
  assert(notesHeard.empty());
  press(D8);
  press(D8);
  press(D4);
  assert(flash["board/sound"] == 1 && !notesHeard.empty());
  run(100);
  home();
  assert(longestNoteMs < 700 && buzzerHz == 0);

  press(D6);
  press(D4);
  run(100);
  shot("buttons");
  // Each button sounds its own note, and only while held.
  assert(buzzerPin == D0 && buzzerHz == 0);
  uint32_t lastNote = 0;
  for (int pin : {D6, D1, D8, D4}) {
    down[pin] = true;
    run(100);
    assert(buzzerHz > lastNote);
    lastNote = buzzerHz;
    down[pin] = false;
    run(100);
    assert(buzzerHz == 0);
  }
  home();
  assert(buzzerHz == 0);
  press(D6);
  press(D4);
  run(300);
  assert(MicNetwork::open);
  micVolume = 200;
  run(500);
  published = 0;
  worstStep = 0;
  notesHeard.clear();
  run(5000);
  // In order, an 800 Hz tone at volume 8 never jumps far between samples.
  assert(published > 100 && worstStep < 600);
  assert(notesHeard.empty()); // listeners would hear it
  shot("mic");
  micVolume = 0;
  run(195000); // never sleeps while streaming
  assert(panel.on && naps == 0);
  home();
  assert(!MicNetwork::open);

  // Dims, sleeps, and the waking press only wakes.
  const std::string beforeSleep = screenText();
  run(40000);
  assert(panel.contrast == 1 && panel.on);
  wakeAt = millis() + 600000;
  wakePin = D4;
  for (int i = 0; i < 180; ++i) { // falls asleep in the middle of a note
    Sound::tone(500, 600);
    run(500);
  }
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
  home();
  assert(bluetooth);
  naps = 0;
  run(130000);
  assert(!panel.on && naps == 0);
  press(D8, 200);
  assert(panel.on);

  puts("Firmware simulation passed");
}
