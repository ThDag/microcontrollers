#include "App.h"
#include "Icons.h"
#include "MicNetwork.h"
#include "Microphone.h"
#include "Sound.h"
#include "Ui.h"

namespace {
using Ui::centered;
constexpr int Radius = 17;
MicAudio::Frame frame;
MicAudio::Cleaner cleaner;
MicAudio::Waveform wave;
int filled;
bool capturing, dirty, connected;
const char *error;
int gain;
uint32_t lastFrame, lastNotice;
uint32_t previousCpuMHz;

void mute() {
  MicNetwork::setMuted(true);
  Microphone::end();
  capturing = false;
  frame = {};
  wave = {};
  filled = 0;
  dirty = true;
}

void closeApp() {
  mute();
  MicNetwork::stop();
  if (previousCpuMHz) {
    setCpuFrequencyMhz(previousCpuMHz);
    previousCpuMHz = 0;
  }
}

void fail(const char *message) {
  closeApp();
  error = message;
  Sound::play(Sound::Error, Sound::Important);
}

void startMic() {
  if (!Microphone::begin())
    return fail("Mic error");
  capturing = true;
  cleaner = {};
  lastFrame = millis();
  MicNetwork::setMuted(false);
  dirty = true;
}

void openApp() {
  error = nullptr;
  connected = false;
  gain = 8;
  // Lower the load before starting the radio. The APB clock stays at 80 MHz.
  previousCpuMHz = getCpuFrequencyMhz();
  setCpuFrequencyMhz(80);
  if (!MicNetwork::begin())
    return fail("Wi-Fi fail");
  startMic();
}

void update(const Buttons &buttons, uint32_t now) {
  if (buttons[ButtonId::RightDown].pressed) {
    if (error)
      openApp();
    else if (capturing) {
      mute();
      MicNetwork::notifyMuted();
      lastNotice = now;
      Sound::play(Sound::Back); // the only one: listeners would hear the rest
    } else
      startMic();
    return;
  }
  if (error)
    return;
  if (!MicNetwork::service())
    return fail("Web error");
  if (buttons[ButtonId::RightUp].pressed) {
    gain = gain == 32 ? 4 : gain * 2;
    dirty = true;
  }
  const bool listening = MicNetwork::listening();
  if (listening != connected) {
    connected = listening;
    dirty = true;
  }
  if (!capturing) {
    if (connected && now - lastNotice >= 500) {
      MicNetwork::notifyMuted();
      lastNotice = now;
    }
    return;
  }

  // Never wait for audio, and only send complete frames.
  const int count = Microphone::read(frame.samples + filled, MicAudio::FrameSamples - filled);
  if (count < 0)
    return fail("Mic error");
  filled += count;
  if (filled == MicAudio::FrameSamples) {
    lastFrame = now;
    filled = 0;
    cleaner.process(frame, gain);
    wave.plot(frame, Radius);
    MicNetwork::publish(frame);
    dirty = true;
  } else if (now - lastFrame > 1000)
    fail("No audio");
}

void draw(Adafruit_SSD1306 &d) {
  dirty = false;
  Ui::title(d, MicNetwork::Name);
  if (error) {
    centered(d, 53, error);
    Ui::menuHint(d, 103);
    Ui::prompt(d, "RETRY");
    return;
  }
  d.fillRect(0, 14, d.width(), 11, SSD1306_WHITE);
  d.setTextColor(SSD1306_BLACK);
  centered(d, 16, !capturing ? "MUTED" : connected ? "LIVE" : "PREVIEW");
  d.setTextColor(SSD1306_WHITE);
  for (int x = 0; x < MicAudio::Columns; ++x) {
    const auto &col = wave.columns[x];
    int top = 45 - col.high, bottom = 45 - col.low;
    if (x) {
      const auto &prev = wave.columns[x - 1];
      top = min(top, 45 - prev.low);
      bottom = max(bottom, 45 - prev.high);
    }
    d.drawFastVLine(x, top, bottom - top + 1, SSD1306_WHITE);
  }
  if (connected)
    centered(d, 71, "Connected");
  else {
    centered(d, 66, "Wi-Fi key");
    centered(d, 76, MicNetwork::password());
  }
  // Narrower spacing around the dots fits the full address in 64 pixels.
  int x = 4;
  for (const char *p = "192.168.4.1"; *p; ++p) {
    if (*p == '.') {
      d.fillRect(x, 92, 2, 2, SSD1306_WHITE);
      x += 3;
    } else {
      d.setCursor(x, 87);
      d.print(*p);
      x += 6;
    }
  }
  d.drawFastHLine(2, 98, 60, SSD1306_WHITE);
  Ui::hintAt(d, 2, 101, ButtonId::RightUp, "Vol ");
  d.print(gain);
  d.print('x');
  Ui::hintAt(d, 2, 111, ButtonId::RightDown, capturing ? "Mute" : "Unmute");
  Ui::menuHint(d, 121);
}

bool needsRedraw() { return dirty; }
bool keepAwake() { return !error; }
}

extern const App micStreamApp = {"MicStream", Icons::Mic, openApp, update, draw,
                               closeApp, nullptr, needsRedraw, keepAwake};
