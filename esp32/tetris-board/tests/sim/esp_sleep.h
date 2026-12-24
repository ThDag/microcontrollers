#pragma once
#define ESP_OK 0
int esp_light_sleep_start();
inline int esp_sleep_enable_gpio_wakeup() { return ESP_OK; }
