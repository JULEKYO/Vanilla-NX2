/* Continuous 48k stereo source; modeled arrival/refill gaps in 256-frame ticks.
 * This is a deterministic stress model, not a reconstruction of actual RF. */
#include "audio_jitter.h"
#include <assert.h>
#include <stdio.h>
static unsigned run(unsigned seed,unsigned scenario){
 AudioJitter j;aj_reset(&j);unsigned hw=0;uint32_t next=0,pending=0;unsigned silence=0,played=0,wait=1;
 uint8_t pcm[AJ_BYTES]={0},out[AJ_BYTES];
 for(unsigned tick=0;tick<6000;tick++){
   if(hw){hw--;played++;}else if(tick>30)silence++;
   /* Worker continues polling even between arrivals, like native 1ms tick.
    * Each modeled tick spans one audio block (5.333ms). */
   uint64_t polled=(uint64_t)tick*5333+1;
   while(hw<aj_hw_limit(&j)&&aj_pop(&j,out,hw,polled))hw++;
   pending++;
   if(--wait==0){
     uint64_t now=(uint64_t)tick*5333+1;
     for(unsigned k=0;k<pending;k++){
       aj_push(&j,pcm,sizeof pcm,now,true,next);next+=AJ_FRAMES;
       while(aj_count(&j)+hw>AJ_MAX){AJSlot *s=aj_slot(&j,j.next);if(s->full&&s->index==j.next){s->full=false;j.stats.dropped++;}else j.stats.missing++;j.next+=AJ_FRAMES;}
       while(hw<aj_hw_limit(&j)&&aj_pop(&j,out,hw,now))hw++;
     }
     pending=0;seed=seed*1664525u+1013904223u;
     /* Regular short arrivals interspersed with rare longer bursts. */
     wait=scenario==0?3:scenario==1?(seed%10<7?2:seed%10<9?5:7):(seed%10<7?1:seed%10<9?4:8);
   }
   assert(aj_count(&j)+hw<=AJ_MAX);
 }
 printf("scenario=%u played=%u empty-ticks=%u lost=%u dropped=%u underruns=%u target=%u\n",scenario,played,silence,j.stats.missing,j.stats.dropped,j.stats.underruns,j.stats.target);
 if(scenario==0)assert(silence==0&&j.stats.dropped==0&&j.stats.underruns==0);
 return silence;
}
int main(void){for(unsigned n=0;n<3;n++)run(123,n);}
