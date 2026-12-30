#include "voice_audio.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main(){
 for(auto s:{"", "  ", "。！？……", "... , !", "🙂✨", "\t\n"})assert(!voice::has_language(s));
 for(auto s:{"你好", "嗯", "好。", "hello!", "123", "OK", "café", "こんにちは"})assert(voice::has_language(s));
 voice::Vad v;v.update(1000);v.update(1000);v.update(1000);
 for(int i=0;i<19;++i){v.update(0);assert(v.speaking());}
 v.update(0);assert(!v.speaking());
 assert(voice::trim_end_silence(16000)==12160);
 assert(voice::trim_end_silence(3200)==3200);
 puts("PASS: meaningful short speech retained, punctuation rejected, 400ms endpoint and bounded silence trim");
}
