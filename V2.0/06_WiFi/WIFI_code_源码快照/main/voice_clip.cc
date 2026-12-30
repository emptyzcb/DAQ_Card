#include "voice_clip.h"
#include "esp_log.h"
#include <algorithm>
#include <cstring>

bool VoiceClip::init() {
    partition_ = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                          static_cast<esp_partition_subtype_t>(0x40), "voice_tmp");
    return partition_ && partition_->size / sector <= max_sectors &&
           partition_->size >= (capacity - ram_samples) * sizeof(int16_t);
}

size_t VoiceClip::physical(size_t page) const {
    return ((first_sector_ + page) % (partition_->size / sector)) * sector;
}

// Erase previously used sectors before opening the microphone gate.
bool VoiceClip::prepare() {
    if (!partition_ || samples_)
        return false;
    const size_t pages = (capacity - ram_samples) / page_samples;
    for (size_t page = 0; page < pages; ++page) {
        const size_t address = physical(page);
        bool &clean = clean_[address / sector];
        if (clean)
            continue;
        if (esp_partition_read(partition_, address, cipher_, sector) != ESP_OK)
            return false;
        if (!std::all_of(cipher_, cipher_ + sector, [](uint8_t b) { return b == 0xff; }) &&
            esp_partition_erase_range(partition_, address, sector) != ESP_OK)
            return false;
        clean = true;
    }
    return true;
}

void VoiceClip::clear() {
    if (partition_)
        first_sector_ = (first_sector_ + saved_pages_) % (partition_->size / sector);
    cipher_key_.clear();
    samples_ = saved_pages_ = 0;
}

// A fresh volatile AES key for every spilled turn. CTR blocks are indexed from the
// start of its flash tail so partial HTTP writes and retries recover identical PCM.
bool VoiceClip::save_page() {
    if (!cipher_key_.start()) return false;
    const size_t addr = physical(saved_pages_);
    if (!cipher_key_.apply(saved_pages_ * sector, reinterpret_cast<const uint8_t *>(page_), cipher_, sector))
        return false;
    if (!clean_[addr / sector])
        return false;
    clean_[addr / sector] = false;
    esp_err_t err = esp_partition_write(partition_, addr, cipher_, sector);
    if (err != ESP_OK) {
        ESP_LOGE("CLIP", "scratch write: %s", esp_err_to_name(err));
        return false;
    }
    ++saved_pages_;
    return true;
}

bool VoiceClip::append(const int16_t *pcm, size_t count) {
    if (!pcm || count > capacity - samples_)
        return false;
    if (samples_ < ram_samples) {
        const size_t n = std::min(ram_samples - samples_, count);
        memcpy(ram_ + samples_, pcm, n * sizeof(*pcm));
        samples_ += n;
        pcm += n;
        count -= n;
    }
    while (count) {
        const size_t offset = (samples_ - ram_samples) % page_samples;
        const size_t n = std::min(page_samples - offset, count);
        memcpy(page_ + offset, pcm, n * sizeof(*pcm));
        samples_ += n;
        pcm += n;
        count -= n;
        if (offset + n == page_samples && !save_page())
            return false;
    }
    return true;
}

bool VoiceClip::read(size_t offset, int16_t *out, size_t count) const {
    if (!out || offset > samples_ || count > samples_ - offset)
        return false;
    if (offset < ram_samples) {
        const size_t n = std::min(ram_samples - offset, count);
        memcpy(out, ram_ + offset, n * sizeof(*out));
        offset += n;
        out += n;
        count -= n;
    }
    while (count) {
        const size_t tail = offset - ram_samples, page = tail / page_samples, at = tail % page_samples;
        const size_t n = std::min(page_samples - at, count);
        if (page == saved_pages_)
            memcpy(out, page_ + at, n * sizeof(*out));
        else {
            auto *bytes = reinterpret_cast<uint8_t *>(out);
            if (esp_partition_read(partition_, physical(page) + at * 2, bytes, n * 2) != ESP_OK ||
                !cipher_key_.apply(tail * 2, bytes, bytes, n * 2))
                return false;
        }
        offset += n;
        out += n;
        count -= n;
    }
    return true;
}
