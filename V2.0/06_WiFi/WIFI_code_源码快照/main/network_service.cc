#include "network_service.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "wifi_config.local.h"
#include "wifi_manager.h"
#include <atomic>
static std::atomic<bool> network_online{false};
static std::atomic<bool> wifi_cue_pending{false};
static void network_task(void *context) {
    auto &wifi = *static_cast<WiFiManager *>(context);
    while (true) {
        if (!wifi.isConnected()) {
            network_online = false;
            if (wifi.connect() != ESP_OK) {
                ESP_LOGW("C3_NET", "BOOT_WIFI: retry fixed Wi-Fi; no button required");
                vTaskDelay(pdMS_TO_TICKS(2000));
                continue;
            }
            esp_wifi_set_ps(WIFI_PS_NONE);
            ESP_LOGI("C3_NET", "BOOT_WIFI: connected IP=%s", wifi.getIpAddress().c_str());
        }
        const bool connected = wifi.isConnected();
        if (connected && !network_online.load())
            wifi_cue_pending = true;
        network_online = connected;
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

esp_err_t start_network() {
    static WiFiManager wifi(FIXED_WIFI_SSID, FIXED_WIFI_PASSWORD);
    return xTaskCreate(network_task, "boot_wifi", 6144, &wifi, 4, nullptr) == pdPASS ? ESP_OK
                                                                                     : ESP_ERR_NO_MEM;
}
bool network_connected() { return network_online.load(); }
bool take_wifi_cue() { return wifi_cue_pending.exchange(false); }
