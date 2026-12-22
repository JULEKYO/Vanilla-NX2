/* SPDX-License-Identifier: GPL-2.0-only
 * Actual mailbox header tested with minimal mock owning AVFrame. */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <sched.h>
typedef struct AVFrame {int width;uint32_t *id;} AVFrame;
static atomic_uint allocated,freed;
static void av_frame_unref(AVFrame *f){if(f->id){free(f->id);atomic_fetch_add(&freed,1);}*f=(AVFrame){0};}
static void av_frame_move_ref(AVFrame *d,AVFrame *s){assert(!d->id);*d=*s;*s=(AVFrame){0};}
#include "latest_frame.h"
static AVFrame pending;
static LatestFrame m={.slot=&pending};
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static atomic_bool done;
#define TOTAL 50000u
static void *producer(void *unused){
 (void)unused;
 for(uint32_t i=1;i<=TOTAL;i++){
  AVFrame f={.width=854,.id=malloc(sizeof(uint32_t))};
  assert(f.id);*f.id=i;atomic_fetch_add(&allocated,1);
  pthread_mutex_lock(&lock);latest_offer(&m,&f,true,i);pthread_mutex_unlock(&lock);
  assert(!f.id&&!f.width);
 }
 atomic_store(&done,true);return NULL;
}
int main(void){
 pthread_t t;assert(pthread_create(&t,NULL,producer,NULL)==0);
 AVFrame dst={0};uint32_t prev=0,count=0;
 for(;;){
  bool valid=false;uint32_t stamp=0;
  pthread_mutex_lock(&lock);
  bool got=latest_take(&m,&dst,&valid,&stamp);
  bool finished=atomic_load(&done)&&!m.slot->width;
  pthread_mutex_unlock(&lock);
  if(got){assert(valid&&dst.id&&stamp==*dst.id&&stamp>prev);prev=stamp;count++;}
  if(finished)break;
  sched_yield();
 }
 pthread_join(t,NULL);assert(prev==TOTAL);av_frame_unref(&dst);latest_clear(&m);
 assert(count+m.replaced==TOTAL);
 assert(atomic_load(&allocated)==TOTAL&&atomic_load(&freed)==TOTAL);
 printf("PASS: %u produced, %u consumed, %u replaced, all freed exactly once\n",TOTAL,count,m.replaced);
}
