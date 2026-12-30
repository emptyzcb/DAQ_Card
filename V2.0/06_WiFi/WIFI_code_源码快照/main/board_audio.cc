#include "board_pins.h"
#include "bsp_board.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mic_pcm.h"
#include <algorithm>
#include <cstring>

// U10 ESP32-C3-WROOM-02-H4, board nets BCLK/LRC/WS/SPK_DIN/MIC_SD.
namespace {
constexpr unsigned rate = 16000, block = 160, descriptors = 4;
i2s_chan_handle_t tx, rx;
int32_t input[2 * block], output[2 * block];
mic::Decoder microphone(0); // U4 SELECT is grounded.
mic::Stats levels;

esp_err_t read_block(size_t frames, int16_t *pcm) {
    size_t received = 0;
    const size_t bytes = frames * 2 * sizeof(int32_t);
    esp_err_t err = i2s_channel_read(rx, input, bytes, &received, 100);
    if (err != ESP_OK)
        return err;
    if (received != bytes)
        return ESP_ERR_INVALID_SIZE;
    if (pcm)
        microphone.decode(input, frames, pcm, levels);
    return ESP_OK;
}

esp_err_t write_frames(size_t frames) {
    const size_t bytes = frames * 2 * sizeof(int32_t);
    size_t sent = 0;
    esp_err_t err = i2s_channel_write(tx, output, bytes, &sent, 200);
    return err == ESP_OK && sent != bytes ? ESP_ERR_INVALID_SIZE : err;
}
} // namespace

esp_err_t board_audio_init() {
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = descriptors;
    chan.dma_frame_num = block;
    chan.auto_clear = true; // Send silence on TX underrun; the amp has a hardware SD_MODE strap.
    esp_err_t err = i2s_new_channel(&chan, &tx, &rx);
    if (err != ESP_OK)
        return err;
    i2s_std_config_t cfg{};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(rate);
    cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = board::bclk;
    cfg.gpio_cfg.ws = board::ws;
    cfg.gpio_cfg.dout = board::speaker_data;
    cfg.gpio_cfg.din = board::microphone_data;
    if ((err = i2s_channel_init_std_mode(tx, &cfg)) != ESP_OK)
        return err;
    if ((err = i2s_channel_init_std_mode(rx, &cfg)) != ESP_OK)
        return err;
    if ((err = gpio_set_pull_mode(board::microphone_data, GPIO_PULLDOWN_ONLY)) != ESP_OK)
        return err;
    if ((err = i2s_channel_enable(tx)) != ESP_OK)
        return err;
    if ((err = i2s_channel_enable(rx)) != ESP_OK)
        return err;
    ESP_LOGI("C3_AUDIO", "ZTS6672 LEFT + MAX98357A: I2S0 16kHz, 32-bit stereo, BCLK=4 WS=5 DOUT=6 DIN=7");
    return ESP_OK;
}

esp_err_t bsp_get_feed_data(bool, int16_t *out, int bytes) {
    if (!out || bytes <= 0 || bytes % 2)
        return ESP_ERR_INVALID_ARG;
    size_t remaining = bytes / 2;
    while (remaining) {
        size_t count = std::min<size_t>(remaining, block);
        esp_err_t err = read_block(count, out);
        if (err != ESP_OK)
            return err;
        remaining -= count;
        out += count;
    }
    if (levels.left.count >= rate) {
        ESP_LOGI("MIC_LEVEL", "L RMS=%.1f R RMS=%.1f OUT RMS=%.1f peak=%d clip=%u", levels.left.rms(),
                 levels.right.rms(), levels.output.rms(), levels.output.peak,
                 static_cast<unsigned>(levels.clipped));
        ESP_LOGI("MIC_RAW", "CAPTURE frames=%u L_nonzero=%u R_nonzero=%u L_changes=%u R_changes=%u",
                 unsigned(levels.raw.frames), unsigned(levels.raw.left_nonzero),
                 unsigned(levels.raw.right_nonzero), unsigned(levels.raw.left_changes),
                 unsigned(levels.raw.right_changes));
        levels = {};
    }
    return ESP_OK;
}

esp_err_t bsp_i2s_flush_rx() {
    for (unsigned i = 0; i <= descriptors; ++i) {
        esp_err_t err = read_block(block, nullptr);
        if (err != ESP_OK)
            return err;
    }
    levels = {};
    microphone.reset();
    return ESP_OK;
}

esp_err_t bsp_play_audio_stream(const uint8_t *pcm, size_t bytes) {
    if (!pcm || bytes % 2)
        return ESP_ERR_INVALID_ARG;
    while (bytes) {
        size_t count = std::min<size_t>(block, bytes / 2);
        for (size_t i = 0; i < count; ++i) {
            int16_t sample;
            memcpy(&sample, pcm + 2 * i, sizeof(sample));
            output[2 * i] = output[2 * i + 1] = int32_t(sample) * 65536;
        }
        esp_err_t err = write_frames(count);
        if (err != ESP_OK)
            return err;
        bytes -= 2 * count;
        pcm += 2 * count;
    }
    return ESP_OK;
}

esp_err_t bsp_audio_stop() {
    memset(output, 0, sizeof(output));
    for (unsigned i = 0; i <= descriptors; ++i) {
        esp_err_t err = write_frames(block);
        if (err != ESP_OK)
            return err;
    }
    return ESP_OK;
}

void bsp_audio_stop_immediate() {
    // No new audio is submitted. The small TX DMA ring drains into silence.
    ESP_ERROR_CHECK_WITHOUT_ABORT(bsp_audio_stop());
}
