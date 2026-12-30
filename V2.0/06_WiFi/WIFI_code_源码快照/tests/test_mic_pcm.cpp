#include "../main/mic_pcm.h"
#include <cassert>
#include <cstdio>
#include <vector>
int main(){
 mic::Decoder left(0),right(1);
 int16_t out[320];int32_t raw[640]{};
 for(int i=0;i<320;++i){raw[2*i]=(i%2?1000:-1000)*65536;raw[2*i+1]=0;}
 mic::Stats stats;
 assert(left.decode(raw,320,out,stats));assert(stats.left.rms()>990&&stats.right.rms()==0);
 assert(out[50]!=0);assert(right.decode(raw,320,out,stats));for(auto s:out)assert(s==0);
 stats={};mic::Decoder dc(0);
 for(int i=0;i<640;++i)raw[i]=2000*65536;
 assert(dc.decode(raw,320,out,stats));for(auto s:out)assert(s==0);assert(stats.left.dc()==2000);
 for(int i=0;i<320;++i)raw[2*i]=(i%2?32767:-32768)*65536;
 assert(left.decode(raw,320,out,stats));assert(stats.clipped>0);for(auto s:out)assert(s>=-32768&&s<=32767);
 assert(!left.decode(nullptr,320,out,stats));
 // Inspect all 32 input bits, independently of PCM conversion and the DC filter.
 mic::Decoder diagnostic(0);stats={};
 for(auto& word:raw)word=0;
 assert(diagnostic.decode(raw,320,out,stats));
 assert(stats.raw.frames==320&&stats.raw.left_or==0&&stats.raw.right_or==0);
 assert(stats.raw.left_nonzero==0&&stats.raw.right_nonzero==0);
 stats={};diagnostic.reset();
 for(int i=0;i<320;++i){raw[2*i]=i%2?0x1234:0x5678;raw[2*i+1]=0;}
 assert(diagnostic.decode(raw,320,out,stats));
 assert(stats.left.peak==0&&stats.output.peak==0); // High 16 bits alone miss these data.
 assert(stats.raw.left_nonzero==320&&stats.raw.right_nonzero==0);
 assert(stats.raw.left_or==0x567c&&stats.raw.left_changes==319);
 assert(stats.raw.right_changes==0);
 stats={};diagnostic.reset();
 for(int i=0;i<320;++i){raw[2*i]=0;raw[2*i+1]=i%2?INT32_MIN:0x7fffffff;}
 assert(diagnostic.decode(raw,320,out,stats));
 assert(stats.raw.right_or==0xffffffffu&&stats.raw.right_changes==319);
 assert(stats.raw.left_or==0&&stats.output.peak==0); // Diagnostics do not switch channel.
 puts("PASS: stereo selection, DC rejection, PCM conversion and saturation");
 puts("PASS: raw 32-bit zeros/low-bit activity/right-only activity distinguished before PCM filtering");
}
