#pragma once
#include <cstdint>
#include <cstddef>
#include <cmath>
namespace mic {
struct ChannelStats {
    double sum=0,squares=0;size_t count=0;int peak=0;
    void add(int x){sum+=x;squares+=double(x)*x;++count;int a=x<0?-x:x;if(a>peak)peak=a;}
    double dc() const{return count?sum/count:0;}
    double rms() const{return count?std::sqrt(std::fmax(0.0,squares/count-dc()*dc())):0;}
};
// Observe the DMA words before bit extraction, channel selection or filtering.
struct RawStats {
    size_t frames=0,left_nonzero=0,right_nonzero=0,left_changes=0,right_changes=0;
    uint32_t left_or=0,right_or=0,last_left=0,last_right=0;
    void add(int32_t left,int32_t right){
        const uint32_t l=static_cast<uint32_t>(left),r=static_cast<uint32_t>(right);
        if(frames){left_changes+=l!=last_left;right_changes+=r!=last_right;}
        left_nonzero+=l!=0;right_nonzero+=r!=0;left_or|=l;right_or|=r;
        last_left=l;last_right=r;++frames;
    }
};
struct Stats {ChannelStats left,right,output;RawStats raw;size_t clipped=0;};
class Decoder {
public:
    // Fixed SELECT wiring: 0=left (GND), 1=right (VDD). No channel auto-switching.
    explicit Decoder(unsigned slot=0):slot_(slot){}
    void reset(){ready_=false;last_=filtered_=0;}
    bool decode(const int32_t* stereo,size_t frames,int16_t* mono,Stats& stats){
        if(!stereo||!mono||slot_>1)return false;
        for(size_t i=0;i<frames;++i){
            stats.raw.add(stereo[2*i],stereo[2*i+1]);
            // Signed 24-bit I2S payload is MSB-aligned in the 32-bit slot.
            const int l=stereo[2*i]>>16,r=stereo[2*i+1]>>16;
            stats.left.add(l);stats.right.add(r);
            const float x=slot_?r:l;
            if(!ready_){last_=x;ready_=true;}
            filtered_=x-last_+0.98f*filtered_;last_=x;
            float value=filtered_*4.0f; // +12dB, clamp rather than integer wrap.
            if(value>32767){value=32767;++stats.clipped;}
            if(value<-32768){value=-32768;++stats.clipped;}
            mono[i]=static_cast<int16_t>(value);stats.output.add(mono[i]);
        }
        return true;
    }
private:
    unsigned slot_;bool ready_=false;float last_=0,filtered_=0;
};
}
