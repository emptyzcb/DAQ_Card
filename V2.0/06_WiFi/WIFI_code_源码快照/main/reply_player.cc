#include "reply_player.h"
#include "ima_adpcm.h"
#include "scratch_cipher.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_timer.h"
#include <algorithm>
#include <cstring>
#include <inttypes.h>
#include <new>

namespace {
constexpr size_t page = 4096, prefix = 16384, max_pcm = 180 * 32000;
size_t next_sector;
bool cursor_initialized;
}

struct ReplyPlayer::Cache {
    const esp_partition_t* partition = nullptr;
    ScratchCipher cipher;
    alignas(4) uint8_t ram[prefix], tail[page], work[page];
    size_t stored=0, pcm_bytes=0, expected=0, first_sector=0;
    ImaAdpcm encoder;
    uint8_t pending_nibble=0;
    bool compact=false;

    bool open(size_t length) {
        if (!length || length%2 || length>max_pcm) return false;
        partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                    static_cast<esp_partition_subtype_t>(0x41),"reply_tmp");
        if (!partition || partition->size < page) {
            ESP_LOGE("WhaleVoice","reply_tmp missing: flash the C3 partition table with idf.py flash");
            return false;
        }
        if (!cursor_initialized) {
            uint32_t seed;
            esp_fill_random(&seed,sizeof(seed));
            next_sector = seed % (partition->size/page);
            cursor_initialized = true;
        }
        first_sector = next_sector;
        expected = length;
        compact = length > prefix + partition->size;
        return !compact || (length+3)/4 <= prefix + partition->size;
    }

    size_t address(size_t n) const {
        return ((first_sector+n) % (partition->size/page))*page;
    }

    bool save_page(size_t n) {
        size_t at=address(n);
        if (esp_partition_read(partition,at,work,page)!=ESP_OK) return false;
        if (!std::all_of(work,work+page,[](uint8_t b){return b==0xff;}) &&
            esp_partition_erase_range(partition,at,page)!=ESP_OK) return false;
        if (!cipher.start() || !cipher.apply(n*page,tail,work,page)) return false;
        if (esp_partition_write(partition,at,work,page)!=ESP_OK) return false;
        next_sector=(at/page+1)%(partition->size/page);
        return true;
    }

    bool append(const uint8_t* src,size_t bytes) {
        while (bytes) {
            const bool in_ram=stored<prefix;
            const size_t offset=in_ram ? stored : (stored-prefix)%page;
            const size_t count=std::min(bytes,(in_ram?prefix:page)-offset);
            memcpy((in_ram?ram:tail)+offset,src,count);
            stored+=count; src+=count; bytes-=count;
            if (!in_ram && offset+count==page && !save_page((stored-prefix)/page-1))
                return false;
        }
        return true;
    }

    bool accept(const uint8_t* src,size_t bytes) {
        if (!src || bytes%2 || bytes>expected-pcm_bytes) return false;
        if (!compact) {
            if (!append(src,bytes)) return false;
            pcm_bytes+=bytes;
            return true;
        }
        uint8_t packed[256];
        size_t used=0;
        for(size_t i=0;i<bytes;i+=2) {
            int16_t sample;
            memcpy(&sample,src+i,2);
            const uint8_t code=encoder.encode(sample);
            if ((pcm_bytes/2)%2) packed[used++]=pending_nibble | (code<<4);
            else pending_nibble=code;
            pcm_bytes+=2;
            if (used==sizeof(packed)) {
                if (!append(packed,used)) return false;
                used=0;
            }
        }
        if (!append(packed,used)) return false;
        return pcm_bytes!=expected || (pcm_bytes/2)%2==0 || append(&pending_nibble,1);
    }

    // Sequential reads decrypt each flash page once. The final partial page stays in RAM.
    const uint8_t* block(size_t offset,size_t& bytes) {
        if (offset<prefix) {
            bytes=std::min(stored,prefix)-offset;
            return ram+offset;
        }
        bytes=std::min(page,stored-offset);
        if (bytes<page) return tail;
        if (esp_partition_read(partition,address((offset-prefix)/page),work,page)!=ESP_OK ||
            !cipher.apply(offset-prefix,work,work,page)) return nullptr;
        return work;
    }
};

ReplyPlayer::ReplyPlayer(VoiceIO ports):io_(ports){}
ReplyPlayer::~ReplyPlayer() = default;

bool ReplyPlayer::start(int64_t request_us,int64_t turn_us,int64_t reply_us) {
    request_us_=request_us;turn_us_=turn_us;reply_us_=reply_us;
    cache_.reset(new(std::nothrow) Cache);
    return cache_!=nullptr;
}

bool ReplyPlayer::enqueue(const uint8_t* data,size_t bytes,size_t total) {
    if (!cache_ || io_.cancelled()) return false;
    if (!cache_->expected) {
        first_pcm_us_=esp_timer_get_time();
        if (!cache_->open(total)) return false;
    }
    return cache_->expected==total && cache_->accept(data,bytes);
}

bool ReplyPlayer::finish() {
    if (!cache_ || !cache_->expected || cache_->pcm_bytes!=cache_->expected || io_.cancelled()) return false;
    const int64_t started=esp_timer_get_time();
    ESP_LOGI("WhaleVoice","TTS_AUDIO_READY: pcm_bytes=%u audio_ms=%u cache=%s",
             unsigned(cache_->pcm_bytes),unsigned(cache_->pcm_bytes/32),cache_->compact?"IMA_ADPCM":"PCM16");
    ImaAdpcm decoder;
    int16_t decoded[640];
    size_t played=0;
    int64_t last_feed=0,max_gap=0;
    for(size_t at=0; at<cache_->stored;) {
        size_t bytes=0;
        const uint8_t* block=cache_->block(at,bytes);
        if (!block) {io_.stop_playback();return false;}
        at+=bytes;
        while (bytes) {
            if (io_.cancelled()) {io_.stop_playback();return false;}
            const size_t count=std::min<size_t>(bytes,cache_->compact?320:sizeof(decoded));
            const uint8_t* src=block;
            size_t output_bytes=count;
            if (cache_->compact) {
                for(size_t i=0;i<count;++i) {
                    decoded[2*i]=decoder.decode(block[i]&15);
                    decoded[2*i+1]=decoder.decode(block[i]>>4);
                }
                src=reinterpret_cast<const uint8_t*>(decoded);
                output_bytes=std::min(count*4,cache_->pcm_bytes-played);
            }
            const int64_t now=esp_timer_get_time();
            if (!played) {
                ESP_LOGI("WhaleVoice","TTS_PLAY_START: reply_to_i2s_ms=%" PRId64 " pcm_to_i2s_ms=%" PRId64
                         " synth_to_i2s_ms=%" PRId64 " turn_to_i2s_ms=%" PRId64,
                         (now-reply_us_)/1000,(now-first_pcm_us_)/1000,
                         (now-request_us_)/1000,turn_us_?(now-turn_us_)/1000:-1);
            } else max_gap=std::max(max_gap,now-last_feed);
            if (!io_.write_pcm(src,output_bytes)) {io_.stop_playback();return false;}
            last_feed=esp_timer_get_time();
            played+=output_bytes;block+=count;bytes-=count;
        }
    }
    if (!io_.finish_playback()) return false;
    ESP_LOGI("WhaleVoice","TTS_LOCAL_PLAY: pcm_bytes=%u elapsed_ms=%" PRId64 " max_feed_gap_ms=%" PRId64,
             unsigned(played),(esp_timer_get_time()-started)/1000,max_gap/1000);
    return played==cache_->expected;
}
