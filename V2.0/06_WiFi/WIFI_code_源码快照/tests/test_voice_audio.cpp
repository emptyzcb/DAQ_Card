#include "../main/voice_audio.h"
#include <cassert>
#include <vector>
#include <cstdio>
#include <fstream>
#include <iterator>
static void put(std::vector<unsigned char>& w,int at,unsigned value,int n){for(int i=0;i<n;++i)w[at+i]=(value>>(8*i))&255;}
int main(int argc,char**argv){
 std::vector<unsigned char>w(48,0); memcpy(w.data(),"RIFF",4);put(w,4,40,4);memcpy(w.data()+8,"WAVEfmt ",8);put(w,16,16,4);put(w,20,1,2);put(w,22,1,2);put(w,24,16000,4);put(w,28,32000,4);put(w,32,2,2);put(w,34,16,2);memcpy(w.data()+36,"data",4);put(w,40,4,4);
 const unsigned char*pcm;size_t bytes;
 assert(voice::wav_pcm(w.data(),w.size(),pcm,bytes)&&bytes==4&&pcm==w.data()+44);
 put(w,24,24000,4);assert(!voice::wav_pcm(w.data(),w.size(),pcm,bytes));put(w,24,16000,4);
 assert(!voice::wav_pcm(w.data(),45,pcm,bytes));put(w,40,0xffffffff,4);assert(!voice::wav_pcm(w.data(),w.size(),pcm,bytes));
 voice::Vad vad;
 for(int i=0;i<10;++i)assert(!vad.update(0));
 assert(!vad.update(1000));assert(!vad.update(1000));assert(vad.update(1000));assert(vad.speaking());
 for(int i=0;i<19;++i)assert(!vad.update(0));assert(vad.update(0));assert(!vad.speaking());
 puts("PASS: WAV format/bounds and VAD onset/end");
 if(argc>1){
  std::ifstream input(argv[1],std::ios::binary);
  std::vector<unsigned char> actual((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>());
  assert(voice::wav_pcm(actual.data(),actual.size(),pcm,bytes));
  printf("PASS: actual server WAV parsed, PCM bytes=%zu\n",bytes);
 }
}
