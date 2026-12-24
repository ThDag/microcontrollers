#include "App.h"
#include "Board.h"
#include "Icons.h"
#include "MicNetwork.h"
#include "Ui.h"
#include <driver/i2s.h>

namespace {
using Ui::centered;
constexpr auto Port = I2S_NUM_0;
constexpr int Radius = 17;
MicAudio::Frame frame;
MicAudio::Waveform wave;
size_t filled;
bool capturing, dirty, connected;
const char *error;
int gain;
uint32_t lastFrame, lastNotice;
uint32_t previousCpuMHz;

void mute() {
  MicNetwork::setMuted(true);
  if (capturing) {
    i2s_driver_uninstall(Port);
    pinMode(Board::MicClock, INPUT);
    capturing = false;
  }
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
}

void startMic() {
  i2s_config_t config = {};
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX | I2S_MODE_PDM);
  config.sample_rate = MicAudio::SampleRate;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 4;
  config.dma_buf_len = MicAudio::FrameSamples;
  if (i2s_driver_install(Port, &config, 0, nullptr) != ESP_OK)
    return fail("Mic error");
  capturing = true;
  i2s_pin_config_t pins = {};
  pins.mck_io_num = pins.bck_io_num = pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.ws_io_num = Board::MicClock;
  pins.data_in_num = Board::MicData;
  // PDM RX uses WS for the microphone clock. 128 x 16 kHz = 2.048 MHz.
  if (i2s_set_pin(Port, &pins) != ESP_OK ||
      i2s_set_pdm_rx_down_sample(Port, I2S_PDM_DSR_16S) != ESP_OK)
    return fail("Mic error");
  lastFrame = millis();
  MicNetwork::setMuted(false);
  dirty = true;
}

void openApp() {
  error = nullptr;
  connected = false;
  gain = 1;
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
    } else
      startMic();
    return;
  }
  if (error)
    return;
  if (!MicNetwork::service())
    return fail("Web error");
  if (buttons[ButtonId::RightUp].pressed) {
    gain = gain == 8 ? 1 : gain * 2;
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

  // Poll DMA without blocking buttons. Only send complete frames.
  size_t count = 0;
  auto *bytes = reinterpret_cast<uint8_t *>(frame.samples);
  if (i2s_read(Port, bytes + filled, sizeof(frame.samples) - filled, &count, 0) != ESP_OK)
    return fail("Mic error");
  filled += count;
  if (filled == sizeof(frame.samples)) {
    lastFrame = now;
    filled = 0;
    frame.amplify(gain);
    wave.plot(frame, Radius);
    MicNetwork::publish(frame);
    dirty = true;
  } else if (now - lastFrame > 1000)
    fail("No audio");
}

void draw(Adafruit_SSD1306 &d) {
  dirty = false;
  centered(d, 2, MicNetwork::Name);
  if (error) {
    centered(d, 53, error);
    centered(d, 70, "D4 Retry");
    return;
  }
  d.fillRect(0, 13, d.width(), 11, SSD1306_WHITE);
  d.setTextColor(SSD1306_BLACK);
  centered(d, 15, !capturing ? "MUTED" : connected ? "LIVE" : "PREVIEW");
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
    centered(d, 73, "Connected");
  else {
    centered(d, 67, "Wi-Fi key");
    centered(d, 78, MicNetwork::password());
  }
  // Narrower spacing around the dots fits the full address in 64 pixels.
  int x = 4;
  for (const char *p = "192.168.4.1"; *p; ++p) {
    if (*p == '.') {
      d.fillRect(x, 95, 2, 2, SSD1306_WHITE);
      x += 3;
    } else {
      d.setCursor(x, 90);
      d.print(*p);
      x += 6;
    }
  }
  d.drawFastHLine(2, 100, 60, SSD1306_WHITE);
  d.setCursor(2, 105);
  d.print(F("D1 Gain "));
  d.print(gain);
  d.print('x');
  d.setCursor(2, 117);
  d.print(capturing ? F("D4 Mute") : F("D4 Unmute"));
}

bool needsRedraw() { return dirty; }
bool keepAwake() { return !error; }
}

extern const App micStreamApp = {"MicStream", Icons::Mic, openApp, update, draw,
                               closeApp, nullptr, needsRedraw, keepAwake};
