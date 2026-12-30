#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
namespace feedback {
enum class Kind {Ready,Standby,WifiConnected};
inline size_t samples(Kind kind){return kind==Kind::Ready?5280:kind==Kind::WifiConnected?4000:14400;}
inline int16_t sample(Kind kind,size_t index){
    const size_t length=samples(kind);
    if(!index||index>=length-1)return 0;
    constexpr double pi=3.14159265358979323846;
    double phase,envelope;
    if(kind==Kind::WifiConnected){
        const double t=double(index)/16000;
        phase=2*pi*(880*t+880*t*t);
        envelope=std::exp(-2*t/0.25)*std::fmin(1.0,double(index)/120)*std::fmin(1.0,double(length-1-index)/160);
    }else if(kind==Kind::Ready){
        size_t local=index,note_length;double hz;
        if(index<1920){hz=1046.5;note_length=1920;}
        else if(index<2400)return 0;
        else {local-=2400;hz=784;note_length=2880;}
        const double t=double(local)/note_length;
        envelope=std::exp(-2.0*t)*std::fmin(1.0,double(local)/120)*std::fmin(1.0,double(note_length-1-local)/160);
        phase=2*pi*hz*local/16000;
    }else{
        const double t=double(index)/16000;
        phase=2*pi*(660*t-330*t*t/(2*0.9));
        envelope=std::exp(-4.0*t/0.9)*std::fmin(1.0,double(index)/160)*std::fmin(1.0,double(length-1-index)/240);
    }
    return static_cast<int16_t>(6500*envelope*std::sin(phase));
}
}
