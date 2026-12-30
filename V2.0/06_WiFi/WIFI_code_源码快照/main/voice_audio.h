#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace voice {
// Keep short real answers (including numbers); reject whitespace/punctuation/emoji only.
inline bool has_language(const char* text){
    bool found=false;
    const auto*p=reinterpret_cast<const unsigned char*>(text);
    while(*p){
        uint32_t c=*p++;int extra=0;
        if(c>=0x80){
            if(c>=0xc2&&c<=0xdf){c&=0x1f;extra=1;}
            else if(c>=0xe0&&c<=0xef){c&=0xf;extra=2;}
            else if(c>=0xf0&&c<=0xf4){c&=7;extra=3;}else return false;
            const int n=extra;
            while(extra--){if((*p&0xc0)!=0x80)return false;c=(c<<6)|(*p++&0x3f);}
            if((n==1&&c<0x80)||(n==2&&c<0x800)||(n==3&&c<0x10000)||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return false;
        }
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||
           (c>=0xc0&&c<=0x2af&&c!=0xd7&&c!=0xf7)||
           (c>=0x3400&&c<=0x9fff)||(c>=0x20000&&c<=0x3134f)||
           (c>=0x3041&&c<=0x3096)||(c>=0x30a1&&c<=0x30fa)||
           (c>=0xac00&&c<=0xd7a3)||(c>=0xff10&&c<=0xff19)||
           (c>=0xff21&&c<=0xff3a)||(c>=0xff41&&c<=0xff5a))found=true;
    }
    return found;
}
// Endpoint is 400ms; retain the last 160ms, never trim a max-duration cut.
inline size_t trim_end_silence(size_t samples){return samples>6400?samples-3840:samples;}
inline uint32_t le(const unsigned char* p, int n) {
    uint32_t v=0; for(int i=0;i<n;++i)v|=uint32_t(p[i])<<(i*8); return v;
}
inline bool wav_pcm(const unsigned char* w,size_t len,const unsigned char*& pcm,size_t& bytes) {
    if(len<12 || memcmp(w,"RIFF",4) || memcmp(w+8,"WAVE",4))return false;
    size_t end=size_t(le(w+4,4))+8;
    if(end>len || end<12)return false;
    bool format=false; pcm=nullptr;bytes=0;
    for(size_t at=12;at+8<=end;) {
        uint32_t n=le(w+at+4,4);size_t begin=at+8;
        if(n>end-begin)return false;
        if(!memcmp(w+at,"fmt ",4)) {
            if(n<16 || le(w+begin,2)!=1 || le(w+begin+2,2)!=1 ||
               le(w+begin+4,4)!=16000 || le(w+begin+8,4)!=32000 ||
               le(w+begin+12,2)!=2 || le(w+begin+14,2)!=16)return false;
            format=true;
        }
        if(!memcmp(w+at,"data",4)){if(!n || n%2)return false;pcm=w+begin;bytes=n;}
        at=begin+n+(n&1);
    }
    return format&&pcm&&bytes;
}
// 20ms frames, 60ms onset and 400ms silence. Energy excludes microphone DC.
class Vad {
public:
    bool speaking() const{return active_;}
    bool update(float rms) {
        if(!active_){
            float threshold=noise_*3.0f+100.0f;
            if(threshold<250)threshold=250;
            if(rms>threshold){if(++loud_>=3){active_=true;quiet_=0;return true;}}
            else {loud_=0;noise_+=0.02f*(rms-noise_);}
        }else{
            float threshold=noise_*1.8f+60; if(threshold<180)threshold=180;
            if(rms<threshold){if(++quiet_>=20){active_=false;loud_=0;return true;}}
            else quiet_=0;
        }
        return false;
    }
private:
    bool active_=false;int loud_=0,quiet_=0;float noise_=30;
};
}
