#pragma once
#include "esp_err.h"
esp_err_t wake_key_start();
bool wake_toggle_pending();
bool take_wake_toggle();
bool take_discard_press();
