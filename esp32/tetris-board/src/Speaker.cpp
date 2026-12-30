#include "Speaker.h"
#include <Arduino.h>
#include <driver/i2s.h>
#include "Board.h"
#include "Sound.h"

namespace Speaker {
namespace {
constexpr auto Port = I2S_NUM_0;
bool running = false;
}

bool begin(int rate) {
  if (running)
    return true;
  Sound::stop();
  i2s_config_t config = {};
  // PDM switches the pin millions of times a second. The coil smooths that out.
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_PDM);
  config.sample_rate = rate;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  // Both channels get the same sample, so their order cannot matter.
  config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 5; // 33 ms at 24 kHz: longer than drawing a frame,
  config.dma_buf_len = 160; // short enough to feel immediate
  config.tx_desc_auto_clear = true; // silence, not a stutter, if the loop is late
  if (i2s_driver_install(Port, &config, 0, nullptr) != ESP_OK)
    return false;
  running = true;
  i2s_pin_config_t pins = {};
  pins.mck_io_num = pins.bck_io_num = pins.ws_io_num = pins.data_in_num = I2S_PIN_NO_CHANGE;
  pins.data_out_num = Board::Buzzer;
  if (i2s_set_pin(Port, &pins) != ESP_OK) {
    end();
    return false;
  }
  return true;
}

int write(const short *samples, int count) {
  int done = 0;
  while (running && done < count) {
    int16_t pairs[128];
    const int n = min(count - done, 64);
    for (int i = 0; i < n; ++i)
      pairs[2 * i] = pairs[2 * i + 1] = samples[done + i];
    size_t bytes = 0;
    if (i2s_write(Port, pairs, n * 4, &bytes, 0) != ESP_OK)
      break;
    done += bytes / 4;
    if (bytes < size_t(n) * 4)
      break;
  }
  return done;
}

void end() {
  if (!running)
    return;
  running = false;
  i2s_driver_uninstall(Port);
  Sound::attach();
}
}
