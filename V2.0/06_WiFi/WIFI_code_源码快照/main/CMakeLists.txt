if(IRONLINK_LEGACY_VOICE)
    idf_component_register(SRCS main.cc network_service.cc board_audio.cc voice_clip.cc scratch_cipher.cc keyWeakUp.cc whale_voice.cc reply_player.cc wifi_manager.cc feedback_audio.cc
        INCLUDE_DIRS "."
        REQUIRES esp_driver_gpio esp_driver_i2s esp_timer esp_wifi esp_netif esp_event
                 esp_partition nvs_flash lwip esp_http_client esp-tls json mbedtls)
else()
    idf_component_register(SRCS ironlink_wifi.c wifi_network.c wifi_store.c
        INCLUDE_DIRS "."
        REQUIRES esp_driver_uart esp_timer esp_wifi esp_netif esp_event nvs_flash lwip mbedtls esp_hw_support)
endif()
