#include "keyWeakUp.h"
#include "board_pins.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>

static std::atomic<bool> key_flag{false}, key_short_press{false};
bool wake_toggle_pending() { return key_flag.load(); }
bool take_wake_toggle() { return key_flag.exchange(false); }
bool take_discard_press() { return key_short_press.exchange(false); }

static void key_task(void *) {
    unsigned held = 0, released = 0;
    while (true) {
        if (gpio_get_level(board::wake_key) == 0) {
            released = 0;
            if (held < 151 && ++held == 150) {
                key_flag.store(true);
                ESP_LOGI("KEY", "GPIO10 long press");
            }
        } else if (++released >= 3) {
            if (held >= 8 && held < 150)
                key_short_press.store(true);
            held = 0;
            released = 3;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

esp_err_t wake_key_start() {
    gpio_config_t cfg{};
    cfg.pin_bit_mask = 1ULL << board::wake_key;
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK)
        return err;
    return xTaskCreate(key_task, "key", 3072, nullptr, 5, nullptr) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
