#pragma once
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>
esp_err_t board_audio_init();
esp_err_t bsp_get_feed_data(bool raw,int16_t *out,int bytes);
esp_err_t bsp_i2s_flush_rx();
esp_err_t bsp_play_audio_stream(const uint8_t *pcm,size_t bytes);
esp_err_t bsp_audio_stop();
void bsp_audio_stop_immediate();
