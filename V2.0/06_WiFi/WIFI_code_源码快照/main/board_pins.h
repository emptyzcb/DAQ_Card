#pragma once
#include "driver/gpio.h"
namespace board {
constexpr gpio_num_t bclk = GPIO_NUM_4;
constexpr gpio_num_t ws = GPIO_NUM_5;
constexpr gpio_num_t speaker_data = GPIO_NUM_6;
constexpr gpio_num_t microphone_data = GPIO_NUM_7;
constexpr gpio_num_t wake_key = GPIO_NUM_10;
}
