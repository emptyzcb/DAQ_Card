#pragma once
#include "voice_audio.h"
#include <algorithm>
namespace voice {
// PCM is released only after a bounded RIFF/fmt/data header is validated.
// Network chunks may end between samples. reset(skip) resumes cached downloads
// without replaying the prefix already submitted to I2S in this attempt.
class WavStream {
public:
    using Sink=bool(*)(void*,const uint8_t*,size_t);
    WavStream(Sink sink,void* context):sink_(sink),context_(context){reset();}
    void reset(size_t skip=0){
        header_size_=received_=file_size_=pcm_size_=pcm_received_=buffer_size_=0;
        skip_=skip;ready_=bad_=false;
    }
    bool feed(const uint8_t* p,size_t n){
        if(bad_||(!p&&n)||n>maximum-received_)return fail();
        received_+=n;
        if(file_size_&&received_>file_size_)return fail();
        while(n&&!ready_){
            if(header_size_==sizeof(header_))return fail();
            header_[header_size_++]=*p++;--n;
            const int state=parse_header();
            if(state<0)return fail();
            if(state>0){ready_=true;if(skip_>pcm_size_||skip_%2)return fail();}
        }
        if(file_size_&&received_>file_size_)return fail();
        if(!ready_)return true;
        size_t count=std::min(n,pcm_size_-pcm_received_);
        pcm_received_+=count;
        if(skip_){const size_t k=std::min(skip_,count);skip_-=k;p+=k;count-=k;}
        while(count){
            const size_t k=std::min(count,sizeof(buffer_)-buffer_size_);
            memcpy(buffer_+buffer_size_,p,k);p+=k;count-=k;buffer_size_+=k;
            if(buffer_size_==sizeof(buffer_)&&!flush())return fail();
        }
        if(pcm_received_==pcm_size_&&!flush())return fail();
        return true;
    }
    size_t pcm_bytes() const {return pcm_size_;}
    bool complete()const{return !bad_&&ready_&&received_==file_size_&&pcm_received_==pcm_size_&&!buffer_size_;}
private:
    static constexpr size_t maximum=5764096;
    Sink sink_;void* context_;
    uint8_t header_[4096];alignas(4) uint8_t buffer_[2048];
    size_t header_size_=0,received_=0,file_size_=0,pcm_size_=0,pcm_received_=0,buffer_size_=0,skip_=0;
    bool ready_=false,bad_=false;
    bool fail(){bad_=true;return false;}
    bool flush(){
        if(!buffer_size_)return true;
        if(buffer_size_%2||!sink_(context_,buffer_,buffer_size_))return false;
        buffer_size_=0;return true;
    }
    int parse_header(){
        if(header_size_<12)return 0;
        if(memcmp(header_,"RIFF",4)||memcmp(header_+8,"WAVE",4))return -1;
        const uint64_t total=uint64_t(le(header_+4,4))+8;
        if(total<44||total>maximum)return -1;
        file_size_=size_t(total);
        bool format=false;
        for(size_t at=12;;){
            if(at>sizeof(header_)-8)return -1;
            if(header_size_<at+8)return 0;
            const size_t bytes=le(header_+at+4,4),start=at+8;
            if(start>file_size_||bytes>file_size_-start)return -1;
            if(!memcmp(header_+at,"data",4)){
                if(!format||!bytes||bytes%2)return -1;
                pcm_size_=bytes;return 1;
            }
            if(!memcmp(header_+at,"fmt ",4)){
                if(bytes<16)return -1;
                if(header_size_<start+16)return 0;
                if(le(header_+start,2)!=1||le(header_+start+2,2)!=1||le(header_+start+4,4)!=16000||
                   le(header_+start+8,4)!=32000||le(header_+start+12,2)!=2||le(header_+start+14,2)!=16)return -1;
                format=true;
            }
            at=start+bytes+(bytes&1);
        }
    }
};
}
