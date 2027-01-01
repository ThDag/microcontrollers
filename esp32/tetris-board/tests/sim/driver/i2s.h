#pragma once
#include <cstddef>
#include <cstdint>
#include <esp_sleep.h>
enum { I2S_NUM_0, I2S_MODE_MASTER = 1, I2S_MODE_RX = 2, I2S_MODE_PDM = 4, I2S_MODE_TX = 8,
       I2S_BITS_PER_SAMPLE_16BIT = 16, I2S_CHANNEL_FMT_ONLY_LEFT, I2S_CHANNEL_FMT_RIGHT_LEFT, I2S_COMM_FORMAT_STAND_I2S,
       ESP_INTR_FLAG_LEVEL1, I2S_PIN_NO_CHANGE = -1, I2S_PDM_DSR_16S };
typedef int i2s_mode_t;
struct i2s_config_t {
  int mode, sample_rate, bits_per_sample, channel_format, communication_format,
      intr_alloc_flags, dma_buf_count, dma_buf_len;
  bool tx_desc_auto_clear;
};
struct i2s_pin_config_t { int mck_io_num, bck_io_num, ws_io_num, data_out_num, data_in_num; };
int i2s_driver_install(int, const i2s_config_t *config, int, void *);
int i2s_driver_uninstall(int);
int i2s_set_pin(int, const i2s_pin_config_t *pins);
int i2s_write(int, const void *data, size_t size, size_t *count, int wait);
inline int i2s_set_pdm_rx_down_sample(int, int) { return ESP_OK; }
int i2s_read(int, void *data, size_t size, size_t *count, int wait);
