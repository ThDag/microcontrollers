#include "Microphone.h"
#include <driver/i2s.h>
#include "Board.h"
#include "MicAudio.h"

namespace Microphone {
namespace {
constexpr auto Port = I2S_NUM_0;
bool running = false;
}

bool begin() {
  if (running)
    return true;
  i2s_config_t config = {};
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX | I2S_MODE_PDM);
  config.sample_rate = MicAudio::SampleRate;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 8; // 160 ms, far longer than any loop
  config.dma_buf_len = 320;
  if (i2s_driver_install(Port, &config, 0, nullptr) != ESP_OK)
    return false;
  running = true;
  i2s_pin_config_t pins = {};
  pins.mck_io_num = pins.bck_io_num = pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.ws_io_num = Board::MicClock;
  pins.data_in_num = Board::MicData;
  // PDM RX uses WS for the microphone clock. 128 x 16 kHz = 2.048 MHz.
  if (i2s_set_pin(Port, &pins) != ESP_OK ||
      i2s_set_pdm_rx_down_sample(Port, I2S_PDM_DSR_16S) != ESP_OK) {
    end();
    return false;
  }
  return true;
}

int read(int16_t *samples, int count) {
  size_t bytes = 0;
  if (!running || i2s_read(Port, samples, count * sizeof(int16_t), &bytes, 0) != ESP_OK)
    return -1;
  const int got = bytes / sizeof(int16_t);
  MicAudio::restoreOrder(samples, got);
  return got;
}

void end() {
  if (!running)
    return;
  i2s_driver_uninstall(Port);
  pinMode(Board::MicClock, INPUT);
  running = false;
}
}
