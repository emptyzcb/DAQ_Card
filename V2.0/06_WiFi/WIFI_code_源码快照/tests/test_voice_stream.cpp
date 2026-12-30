#include "../main/wav_stream.h"
#include "../main/feedback_tones.h"
#include <cassert>
#include <vector>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <iterator>
static bool collect(void*ctx,const uint8_t*p,size_t n){auto&v=*static_cast<std::vector<uint8_t>*>(ctx);assert(n%2==0);v.insert(v.end(),p,p+n);return true;}
static void put(std::vector<uint8_t>&w,size_t at,uint32_t x,int n){for(int i=0;i<n;++i)w[at+i]=(x>>(8*i))&255;}
static std::vector<uint8_t> wav(){std::vector<uint8_t>w(44+8192);memcpy(w.data(),"RIFF",4);put(w,4,w.size()-8,4);memcpy(w.data()+8,"WAVEfmt ",8);put(w,16,16,4);put(w,20,1,2);put(w,22,1,2);put(w,24,16000,4);put(w,28,32000,4);put(w,32,2,2);put(w,34,16,2);memcpy(w.data()+36,"data",4);put(w,40,8192,4);for(size_t i=44;i<w.size();++i)w[i]=i%251;return w;}
static void fragmented(const std::vector<uint8_t>&w,size_t step){std::vector<uint8_t>v;voice::WavStream s(collect,&v);for(size_t i=0;i<w.size();i+=step){size_t n=std::min(step,w.size()-i);assert(s.feed(w.data()+i,n));}assert(s.complete());assert(v.size()>0);}
int main(int argc,char**argv){auto w=wav();for(size_t n:{1,3,7,128,4096})fragmented(w,n);
 std::vector<uint8_t>v;voice::WavStream s(collect,&v);assert(s.feed(w.data(),44+4096));assert(!s.complete());assert(v.size()==4096);s.reset(v.size());assert(s.feed(w.data(),w.size()));assert(s.complete());assert(v==std::vector<uint8_t>(w.begin()+44,w.end()));
 auto bad=w;put(bad,22,2,2);v.clear();s.reset();assert(!s.feed(bad.data(),bad.size()));assert(v.empty());
 bad=w;put(bad,40,0xfffffffe,4);s.reset();assert(!s.feed(bad.data(),bad.size()));
 s.reset();assert(s.feed(w.data(),w.size()-1));assert(!s.complete());
 s.reset();assert(s.feed(w.data(),w.size()));assert(s.complete());uint8_t extra=0;assert(!s.feed(&extra,1));
 auto junk=w;junk.insert(junk.begin()+36,12,0);memcpy(junk.data()+36,"JUNK",4);put(junk,40,3,4);put(junk,4,junk.size()-8,4);fragmented(junk,3);
 for(auto kind:{feedback::Kind::Ready,feedback::Kind::Standby}){auto len=feedback::samples(kind);assert(len>3200&&len<=16000);assert(feedback::sample(kind,0)==0);assert(feedback::sample(kind,len-1)==0);int peak=0;for(size_t i=0;i<len;++i){int x=feedback::sample(kind,i);if(x<0)x=-x;if(x>peak)peak=x;}assert(peak>1000&&peak<=7000);}
 if(argc>1){std::ifstream f(argv[1],std::ios::binary);std::vector<uint8_t>actual((std::istreambuf_iterator<char>(f)),{});fragmented(actual,17);}
 puts("PASS: fragmented WAV, header validation, truncation/overflow, resume without duplicate, local tones");}
