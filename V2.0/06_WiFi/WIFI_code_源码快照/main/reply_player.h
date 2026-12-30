#pragma once
#include "voice_ports.h"
#include <memory>

class ReplyPlayer {
public:
    explicit ReplyPlayer(VoiceIO ports);
    ~ReplyPlayer();
    bool start(int64_t request_us, int64_t turn_us, int64_t reply_us);
    bool enqueue(const uint8_t* data, size_t bytes, size_t total_pcm_bytes);
    bool finish();
private:
    struct Cache;
    std::unique_ptr<Cache> cache_;
    VoiceIO io_;
    int64_t request_us_=0, turn_us_=0, reply_us_=0, first_pcm_us_=0;
};
