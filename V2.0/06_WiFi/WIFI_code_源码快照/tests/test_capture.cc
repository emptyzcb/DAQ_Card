#include "voice_clip.h"
#include "turn_recorder.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <random>

static const esp_partition_t partition{0xf0000};
static std::vector<uint8_t> flash(partition.size,0x5a);
static bool deny_write;
static unsigned erases;
const esp_partition_t* esp_partition_find_first(int,esp_partition_subtype_t sub,const char* label) {
    return sub==host_scratch && !strcmp(label,"voice_tmp") ? &partition : nullptr;
}
int esp_partition_read(const esp_partition_t*,size_t at,void* dst,size_t n) {
    assert(at+n<=flash.size()); memcpy(dst,flash.data()+at,n); return 0;
}
int esp_partition_erase_range(const esp_partition_t*,size_t at,size_t n) {
    assert(at%4096==0 && n==4096 && at+n<=flash.size());
    std::fill_n(flash.begin()+at,n,0xff); ++erases; return 0;
}
int esp_partition_write(const esp_partition_t*,size_t at,const void* src,size_t n) {
    assert(at+n<=flash.size());
    assert(std::all_of(flash.begin()+at,flash.begin()+at+n,[](uint8_t v){return v==0xff;}));
    if (deny_write) return -1;
    memcpy(flash.data()+at,src,n); return 0;
}
void esp_fill_random(void* dst,size_t n) {
    static std::mt19937 random(173);
    for (size_t i=0;i<n;++i) static_cast<uint8_t*>(dst)[i]=uint8_t(random());
}
int main() {
    VoiceClip clip;
    assert(clip.init());
    std::vector<int16_t> input(clip.capacity),output(clip.capacity);
    std::mt19937 random(90);
    for (auto& s : input) s=int16_t(random());
    for (int turn=0;turn<4;++turn) {
        assert(clip.prepare());
        auto before=erases;
        for(size_t at=0;at<input.size();at+=320) assert(clip.append(input.data()+at,320));
        assert(clip.size()==240000 && !clip.append(input.data(),1) && before==erases);
        assert(clip.read(0,output.data(),output.size()) && input==output);
        for(size_t at=177;at+719<input.size();at+=707) {
            assert(clip.read(at,output.data(),719));
            assert(std::equal(output.begin(),output.begin()+719,input.begin()+at));
        }
        assert(!clip.read(clip.size(),output.data(),1)); clip.clear();
    }
    assert(clip.prepare()); deny_write=true;
    assert(!clip.append(input.data(),input.size()));
    clip.clear(); deny_write=false; assert(clip.prepare());
    TurnRecorder recorder(clip);
    int16_t frame[320]{};
    using Result=TurnRecorder::Result;
    for(int i=0;i<15;++i) assert(recorder.feed(frame)==Result::listening);
    for(int i=0;i<320;++i) frame[i]=i%2?1700:-1700;
    assert(recorder.feed(frame)==Result::listening); assert(recorder.feed(frame)==Result::listening);
    assert(recorder.feed(frame)==Result::started);
    std::fill_n(frame,320,0);
    for(int i=0;i<19;++i) assert(recorder.feed(frame)==Result::listening);
    assert(recorder.feed(frame)==Result::ready);
    assert(recorder.submit_samples()==voice::trim_end_silence(3200+320+20*320));
    recorder.reset(); assert(!clip.size()); assert(clip.prepare());
    for(int i=0;i<320;++i) frame[i]=i%2?1700:-1700;
    for(size_t i=0;i<750;++i) {
        auto result=recorder.feed(frame);
        assert(result==(i==749?Result::ready : i==2?Result::started:Result::listening));
    }
    assert(recorder.submit_samples()==240000);
    puts("PASS: 15s PCM, sector wrap, exact replay, write failure recovery, VAD and silence trim");
}
