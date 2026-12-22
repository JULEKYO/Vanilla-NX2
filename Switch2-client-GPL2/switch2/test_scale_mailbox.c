/* SPDX-License-Identifier: GPL-2.0-only
 * Exercise worker-generation and two latest-only mailboxes using actual
 * header's reference ownership operations. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct AVFrame {int width;uint32_t *id;} AVFrame;
static unsigned allocs,frees;
static void av_frame_unref(AVFrame *f){if(f->id){free(f->id);frees++;}*f=(AVFrame){0};}
static void av_frame_move_ref(AVFrame *d,AVFrame *s){assert(!d->id);*d=*s;*s=(AVFrame){0};}
#include "latest_frame.h"
static AVFrame frame(unsigned id){AVFrame f={.width=854,.id=malloc(sizeof(uint32_t))};assert(f.id);*f.id=id;allocs++;return f;}
int main(void){
 AVFrame raw={0},scaled={0},work={0},out={0},display={0};
 LatestFrame r={.slot=&raw},s={.slot=&scaled};uint32_t gen=0,stamp,g;bool valid;
 AVFrame a=frame(1);latest_offer(&r,&a,true,1);
 assert(latest_take(&r,&work,&valid,&stamp));g=gen;
 // Reset while scaler is busy, then reject previous generation.
 gen++;latest_clear(&r);latest_clear(&s);
 out=frame(1);if(g==gen)latest_offer(&s,&out,valid,stamp);av_frame_unref(&work);av_frame_unref(&out);
 assert(!latest_take(&s,&display,&valid,&stamp));
 // Latest wins at both bounded queue stages; source timestamp preserved.
 for(unsigned i=2;i<=10;i++){AVFrame b=frame(i);latest_offer(&r,&b,true,i);}
 assert(latest_take(&r,&work,&valid,&stamp)&&stamp==10&&*work.id==10);g=gen;
 out=frame(stamp);if(g==gen)latest_offer(&s,&out,valid,stamp);av_frame_unref(&work);av_frame_unref(&out);
 AVFrame b=frame(11);latest_offer(&r,&b,true,11);
 assert(latest_take(&r,&work,&valid,&stamp)&&stamp==11);out=frame(stamp);latest_offer(&s,&out,valid,stamp);
 av_frame_unref(&work);av_frame_unref(&out);
 assert(latest_take(&s,&display,&valid,&stamp)&&stamp==11&&*display.id==11);
 av_frame_unref(&display);latest_clear(&r);latest_clear(&s);
 assert(allocs==frees&&r.replaced==8&&s.replaced==1);
 puts("PASS: bounded raw+converted mailbox, generation invalidation, latest timestamp and all owned references freed");
}
