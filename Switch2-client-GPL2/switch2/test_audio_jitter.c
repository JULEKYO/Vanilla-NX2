/* SPDX-License-Identifier: GPL-2.0-only */
#include "audio_jitter.h"
#include <assert.h>
#include <stdio.h>
static void block(AudioJitter*j,unsigned n,uint64_t t){uint8_t data[AJ_BYTES];memset(data,n&255,sizeof data);aj_push(j,data,sizeof data,t,true,n*AJ_FRAMES);}
int main(void){
 AudioJitter j;uint8_t out[AJ_BYTES];aj_reset(&j);
 block(&j,1,1000);block(&j,0,2000);assert(!aj_pop(&j,out,0,2500));block(&j,2,3000);
 assert(aj_pop(&j,out,0,3000)&&out[0]==0);assert(aj_pop(&j,out,1,3000)&&out[0]==1);assert(aj_pop(&j,out,2,3000)&&out[0]==2);assert(!aj_pop(&j,out,3,3000));
 assert(j.stats.reordered==1);
 block(&j,4,7000);assert(aj_pop(&j,out,1,7000)&&out[0]==0);assert(j.stats.missing==1&&j.stats.concealed==1);
 block(&j,3,7500);assert(j.stats.late==1);assert(aj_pop(&j,out,1,8000)&&out[0]==4);
 assert(!aj_pop(&j,out,0,9000));assert(j.stats.underruns==1&&j.stats.target==5);
 block(&j,5,10000);assert(!aj_pop(&j,out,0,10000));block(&j,6,11000);assert(aj_pop(&j,out,0,11000)&&out[0]==5);aj_note_submitted(&j,11000);
 AJStats stats=aj_snapshot(&j,1,14000);assert(stats.buffered==2&&stats.starve_total_us==2000&&stats.starve_max_us==2000);
 aj_reset(&j);for(unsigned i=0;i<20;i++)block(&j,i,i*1000u);assert(aj_count(&j)==AJ_MAX);assert(j.stats.dropped==14);
 assert(aj_pop(&j,out,0,20000)&&out[0]==14);
 aj_reset(&j);uint8_t data[AJ_BYTES*3];memset(data,12,sizeof data);
 aj_push(&j,data,600,1000,false,0);aj_push(&j,data+600,sizeof data-600,2000,false,0);
 assert(aj_count(&j)==3&&aj_pop(&j,out,0,2000)&&out[0]==12);assert(j.stats.packets==2);
 aj_reset(&j);block(&j,0xfffffe,1000);block(&j,0xffffff,2000);block(&j,0,3000);
 assert(aj_pop(&j,out,0,3000)&&out[0]==254);assert(aj_pop(&j,out,1,3000)&&out[0]==255);assert(aj_pop(&j,out,1,4000)&&out[0]==0);
 puts("PASS: jitter startup, reorder, missing concealment, late drop, underrun adaptation, bounded queue, legacy variable PCM, frame index wrap");
}
