#include "reply_player.h"
#include "esp_partition.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static const esp_partition_t part{0x170000};
static std::vector<uint8_t> flash(part.size,0x5a), played;
static bool cancelled, fail_write, fail_read, stop_during_play;
static unsigned drains, stops, writes;

const esp_partition_t* esp_partition_find_first(int,esp_partition_subtype_t sub,const char* label) {
    return int(sub)==0x41 && !strcmp(label,"reply_tmp") ? &part : nullptr;
}
int esp_partition_read(const esp_partition_t*,size_t at,void* dst,size_t bytes) {
    assert(at+bytes<=flash.size());
    if(fail_read) return -1;
    memcpy(dst,flash.data()+at,bytes);return 0;
}
int esp_partition_erase_range(const esp_partition_t*,size_t at,size_t bytes) {
    assert(at%4096==0 && bytes==4096 && at+bytes<=flash.size());
    std::fill_n(flash.begin()+at,bytes,0xff);return 0;
}
int esp_partition_write(const esp_partition_t*,size_t at,const void* src,size_t n) {
    assert(at+n<=flash.size() && std::all_of(flash.begin()+at,flash.begin()+at+n,[](uint8_t v){return v==0xff;}));
    if(fail_write)return -1;
    memcpy(flash.data()+at,src,n);++writes;return 0;
}
int64_t esp_timer_get_time(){static int64_t now;return ++now;}
void esp_fill_random(void* p,size_t n){memset(p,0xa5,n);}
static VoiceIO io{
    [](){return cancelled;},
    [](const uint8_t* data,size_t bytes){
        played.insert(played.end(),data,data+bytes);
        if(stop_during_play)cancelled=true;
        return true;
    },
    [](){++drains;return true;},
    [](){++stops;}
};

static void roundtrip(size_t samples,bool lossless) {
    std::vector<int16_t> pcm(samples);
    for(size_t i=0;i<samples;++i)pcm[i]=int16_t(14000*sin(i*0.055));
    const auto* raw=reinterpret_cast<const uint8_t*>(pcm.data());
    const size_t bytes=samples*2;
    ReplyPlayer player(io);assert(player.start(1,1,1));played.clear();
    for(size_t at=0;at<bytes;){
        size_t n=std::min<size_t>(514,bytes-at);
        assert(player.enqueue(raw+at,n,bytes));at+=n;
        assert(played.empty());
    }
    assert(player.finish());assert(played.size()==bytes);
    if(lossless) assert(!memcmp(played.data(),raw,bytes));
    else {
        double squared=0;
        for(size_t i=0;i<samples;++i){int16_t value;memcpy(&value,played.data()+2*i,2);
            squared+=std::pow(double(pcm[i])-value,2);}
        assert(std::sqrt(squared/samples)<200);
    }
}
int main(){
    roundtrip(10,true);assert(!writes);
    roundtrip(201216/2,true);
    roundtrip((part.size+16384)/2,true);
    roundtrip((part.size+16384)/2+1,false);
    roundtrip(180*16000,false);
    assert(drains==5 && !stops);
    std::vector<uint8_t> data(48000,0);played.clear();
    {ReplyPlayer p(io);assert(p.start(1,1,1));assert(p.enqueue(data.data(),1000,48000));
     assert(!p.finish() && played.empty());}
    {ReplyPlayer p(io);assert(p.start(1,1,1));fail_write=true;
     assert(!p.enqueue(data.data(),48000,48000));assert(played.empty());fail_write=false;}
    {ReplyPlayer p(io);assert(p.start(1,1,1));assert(p.enqueue(data.data(),48000,48000));
     fail_read=true;assert(!p.finish() && stops==1);fail_read=false;}
    {ReplyPlayer p(io);assert(p.start(1,1,1));assert(p.enqueue(data.data(),48000,48000));
     stop_during_play=true;assert(!p.finish() && stops==2);}
    puts("PASS: no playback during receive, byte-exact normal replies, flash wrap, odd and 180s compact replies, truncation, failures and standby");
}
