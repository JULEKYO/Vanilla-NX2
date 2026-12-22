#include "../wiiu/stream-plugin/src/audio_ring.h"
#include <cassert>
#include <cstdio>
int main(){AudioRing<8192> r; uint32_t src=0,dst=0;unsigned sent=0,partial=0;int32_t l[144],rr[144];int16_t out[512];
 for(unsigned ms=0;ms<3000;ms++){
  if(ms%3==0){for(unsigned i=0;i<144;i++){l[i]=static_cast<int>(src%30000);rr[i]=-l[i];src++;}r.write(l,rr,144);}
  if(ms%2==0){size_t n=r.readFull(out,256);if(n){assert(n==256);for(unsigned i=0;i<256;i++){assert(out[i*2]==static_cast<int>(dst%30000));assert(out[i*2+1]==-out[i*2]);dst++;}sent++;}else partial++;}
 }
 while(r.readFull(out,256)){for(unsigned i=0;i<256;i++){assert(out[i*2]==static_cast<int>(dst%30000));assert(out[i*2+1]==-out[i*2]);dst++;}sent++;}
 assert(src-dst<256);assert(src==144000&&dst==143872&&sent==562&&partial>0);
 r.discard();assert(r.readFull(out,256)==0);
 for(unsigned i=0;i<144;i++){l[i]=32000;rr[i]=-40000;}r.write(l,rr,144);assert(r.readFull(out,256)==0);r.write(l,rr,144);assert(r.readFull(out,256)==256&&out[0]==32000&&out[1]==-32768);
 r.discard();assert(r.readFull(out,256)==0);
 puts("PASS: 144-frame AX/2ms net polling, all 143872 complete PCM frames retained, partial tail preserved, discard and saturation");}
