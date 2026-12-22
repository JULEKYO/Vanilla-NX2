/* Simulate sustained PCM with receive/worker service grouped every 16ms.
 * No network loss; each synthetic 256-frame block is played in 5.333ms. */
#include "audio_jitter.h"
#include <assert.h>
#include <stdio.h>
#ifndef OLD_IMPL
#define HW_LIMIT(j) aj_hw_limit(j)
#else
#define HW_LIMIT(j) 2u
#endif
static void run(void){
 AudioJitter j;aj_reset(&j);unsigned hw=0;uint32_t next=0;unsigned silence=0,played=0;
 uint8_t pcm[AJ_BYTES]={0},out[AJ_BYTES];
 for(unsigned tick=0;tick<6000;tick++){
   if(hw){hw--;played++;}else if(tick>30)silence++;
   if(tick%3)continue;
   uint64_t now=(uint64_t)tick*5333;
   for(unsigned k=0;k<3;k++){
      aj_push(&j,pcm,sizeof pcm,now,true,next);next+=AJ_FRAMES;
      while(aj_count(&j)+hw>AJ_MAX){AJSlot *s=aj_slot(&j,j.next);if(s->full&&s->index==j.next){s->full=false;j.stats.dropped++;}else j.stats.missing++;j.next+=AJ_FRAMES;}
      while(hw<HW_LIMIT(&j)&&aj_pop(&j,out,hw,now))hw++;
   }
   assert(aj_count(&j)+hw<=AJ_MAX);
 }
 printf("played=%u empty-ticks=%u lost=%u dropped=%u underrun-events=%u target=%u\n",played,silence,j.stats.missing,j.stats.dropped,j.stats.underruns,j.stats.target);
 #ifndef OLD_IMPL
 assert(silence<8);assert(j.stats.dropped<8);assert(played>=5990);
 #else
 assert(silence>1000&&j.stats.dropped>1000);
 #endif
}
int main(void){run();}
