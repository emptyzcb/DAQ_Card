#pragma once
#include "esp_partition.h"
#include "scratch_cipher.h"
#include "voice_ports.h"

class VoiceClip final : public PcmStore {
  public:
    static constexpr size_t capacity = 16000 * 15;
    bool init();
    bool prepare();
    size_t limit() const override { return capacity; }
    void clear() override;
    bool append(const int16_t *pcm, size_t count) override;
    size_t size() const override { return samples_; }
    bool read(size_t offset, int16_t *out, size_t count) const override;

  private:
    static constexpr size_t ram_samples = 16000;
    static constexpr size_t sector = 4096;
    static constexpr size_t page_samples = sector / sizeof(int16_t);
    size_t physical(size_t page) const;
    bool save_page();
    const esp_partition_t *partition_ = nullptr;
    int16_t ram_[ram_samples]{}, page_[page_samples]{};
    uint8_t cipher_[sector]{};
    size_t samples_ = 0, saved_pages_ = 0, first_sector_ = 0;
    ScratchCipher cipher_key_;
    static constexpr size_t max_sectors = 0xf0000 / sector;
    bool clean_[max_sectors]{};
};
