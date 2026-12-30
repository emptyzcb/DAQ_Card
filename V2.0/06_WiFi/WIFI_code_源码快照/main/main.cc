#include "bsp_board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "feedback_audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "keyWeakUp.h"
#include "network_service.h"
#include "nvs_flash.h"
#include "turn_recorder.h"
#include "voice_clip.h"
#include "whale_voice.h"
static const char *TAG = "C3_WHALE";

extern "C" void app_main() {
    ESP_ERROR_CHECK(nvs_flash_init()); // Do not erase private/pending records on startup failures.
    ESP_ERROR_CHECK(start_network());
    ESP_ERROR_CHECK(board_audio_init());
    ESP_ERROR_CHECK(wake_key_start());
    ESP_ERROR_CHECK(play_boot_prompt());
    static VoiceClip record;
    ESP_ERROR_CHECK(record.init() ? ESP_OK : ESP_ERR_NOT_FOUND);
    whale_voice_bind(
        {wake_toggle_pending,
         [](const uint8_t *pcm, size_t bytes) { return bsp_play_audio_stream(pcm, bytes) == ESP_OK; },
         []() { return bsp_audio_stop() == ESP_OK; }, bsp_audio_stop_immediate});
    ESP_LOGI(TAG, "C3 firmware: long press GPIO10 for conversation; PCM clip limit 15 seconds");
    bool awake = false, ready = false, listening_announced = false, capture_needs_flush = true;
    int64_t next_health_us = 0, last_health_us = 0;
    static TurnRecorder recorder(record);
    static int16_t frame[TurnRecorder::frame_samples];
    ESP_LOGI(TAG, "Pure voice on Little Whale; standby until GPIO10 long press (active LOW, 1500ms); "
                  "automatic VAD turns");
    while (true) {
        if (take_wake_toggle()) {
            take_discard_press();
            awake = !awake;
            recorder.reset();
            capture_needs_flush = true;
            listening_announced = false;
            if (!awake) {
                whale_voice_cancel_turn();
                whale_voice_close();
                bsp_audio_stop_immediate();
                ESP_ERROR_CHECK(play_feedback(feedback::Kind::Standby));
                ESP_LOGI(TAG, "STANDBY: microphone conversation disabled; Wi-Fi remains connected");
            } else {
                if (esp_timer_get_time() - last_health_us > 30000000) {
                    ready = false;
                    next_health_us = 0;
                }
                ESP_LOGI(TAG, "WAKE: waiting for network/session readiness before ding-dong");
            }
        }
        if (!network_connected()) {
            ready = false;
            listening_announced = false;
            next_health_us = 0;
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        // Only the main task owns playback: never overlap a cue with boot/TTS audio.
        if (take_wifi_cue()) {
            ESP_ERROR_CHECK(play_feedback(feedback::Kind::WifiConnected));
            capture_needs_flush = true;
            recorder.reset();
        }
        if (!ready) {
            if (esp_timer_get_time() >= next_health_us) {
                ready = whale_voice_ready();
                next_health_us = esp_timer_get_time() + 3000000;
                if (ready)
                    last_health_us = esp_timer_get_time();
            }
            if (!ready) {
                vTaskDelay(pdMS_TO_TICKS(50));
                continue;
            }
        }
        if (!awake) {
            if (esp_timer_get_time() - last_health_us > 30000000)
                ready = false;
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        if (!whale_voice_resume()) {
            ESP_LOGW(TAG, "Pending server turn; same request ID retained");
            for (int i = 0; i < 10 && !wake_toggle_pending(); ++i)
                vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        if (wake_toggle_pending())
            continue;
        if (take_discard_press()) {
            recorder.reset();
            capture_needs_flush = true;
            ESP_LOGI(TAG, "Recording discarded; preparing fresh capture");
        }
        if (capture_needs_flush && !record.prepare()) {
            ESP_LOGE(TAG, "Recording storage unavailable");
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        if (!listening_announced) {
            ESP_ERROR_CHECK(play_feedback(feedback::Kind::Ready));
            capture_needs_flush = true;
            listening_announced = true;
        }
        if (capture_needs_flush) {
            const esp_err_t flushed = bsp_i2s_flush_rx();
            if (flushed != ESP_OK) {
                ESP_LOGW(TAG, "MIC_RX_FLUSH failed (%d); capture paused, retrying",
                         static_cast<int>(flushed));
                vTaskDelay(pdMS_TO_TICKS(50));
                continue;
            }
            recorder.reset();
            capture_needs_flush = false;
            ESP_LOGI(TAG, "LISTENING_READY: speak now; free_heap=%u largest_block=%u",
                     unsigned(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
                     unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
        }
        if (wake_toggle_pending())
            continue;
        if (bsp_get_feed_data(false, frame, sizeof(frame)) != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        const auto result = recorder.feed(frame);
        if (result == TurnRecorder::Result::started)
            ESP_LOGI(TAG, "SPEECH_START");
        if (result == TurnRecorder::Result::storage_error) {
            ESP_LOGE(TAG, "Recording storage failed; discarding incomplete turn");
            recorder.reset();
            capture_needs_flush = true;
        }
        if (result == TurnRecorder::Result::ready) {
            const size_t samples = recorder.submit_samples();
            ESP_LOGI(TAG, "VOICE_SUBMIT: duration_ms=%u", static_cast<unsigned>(samples / 16));
            if (!whale_voice_turn(record, samples))
                ESP_LOGW(TAG, "Voice turn incomplete; see stage logs");
            recorder.reset();
            capture_needs_flush = true;
        }
    }
}
