#pragma once
#include <cstddef>
#include <cstdint>

// PCM16LE mono at 16 kHz. Random reads let HTTP replay the same body after short writes/retries.
struct PcmSource {
    virtual size_t size() const = 0;
    virtual bool read(size_t sample_offset, int16_t *out, size_t count) const = 0;
    virtual ~PcmSource() = default;
};

// Write side of the recorder. VAD and pre-roll can use any bounded PCM store.
struct PcmStore : PcmSource {
    virtual size_t limit() const = 0;
    virtual void clear() = 0;
    virtual bool append(const int16_t *samples, size_t count) = 0;
};

// Application injects a speaker and a cancellation signal into the cloud module.
struct VoiceIO {
    bool (*cancelled)();
    bool (*write_pcm)(const uint8_t *, size_t);
    bool (*finish_playback)();
    void (*stop_playback)();
};
