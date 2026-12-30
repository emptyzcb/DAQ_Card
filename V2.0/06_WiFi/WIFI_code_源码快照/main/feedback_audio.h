#pragma once
#include "feedback_tones.h"
#include "esp_err.h"
esp_err_t play_feedback(feedback::Kind kind);

esp_err_t play_boot_prompt();
