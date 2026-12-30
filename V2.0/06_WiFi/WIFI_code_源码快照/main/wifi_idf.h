#ifndef IRONLINK_WIFI_IDF_H
#define IRONLINK_WIFI_IDF_H
#include "freertos/FreeRTOS.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "lwip/inet.h"
#include "mbedtls/platform_util.h"
#include "nvs_flash.h"
#if __has_include("wifi_config.local.h")
#include "wifi_config.local.h"
#else
#define FIXED_WIFI_SSID ""
#define FIXED_WIFI_PASSWORD ""
#endif

#endif
