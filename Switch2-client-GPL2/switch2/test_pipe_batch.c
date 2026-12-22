/* SPDX-License-Identifier: GPL-2.0-only */
#include "pipe_batch.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 // No deliberate sleep on an empty queue, at least one event always allowed.
 assert(pipe_batch_can_poll(0,true,0,999999));
 assert(pipe_batch_can_poll(2,true,10000,17999));
 assert(!pipe_batch_can_poll(2,true,10000,18000));
 assert(!pipe_batch_can_poll(32,true,10000,10000));
 assert(pipe_batch_can_poll(31,false,0,999999));
 assert(!pipe_batch_can_poll(32,false,0,0));
 // Every queued reference is drained across multiple batches without drops,
 // while only the newest decoded image in each batch is presented.
 unsigned decoded=0,display=0,last=0;
 uint64_t time=0;
 while(decoded<60){
    uint64_t start=time;unsigned i=0;
    for(;decoded<60&&pipe_batch_can_poll(i,true,start,time);i++){decoded++;time+=2100;}
    assert(i>0);last=decoded;display++;
 }
 assert(decoded==60&&last==60&&display==15);
 puts("PASS: bounded Pipe drain, no reference event skipped, newest decoded frame per batch (model)");
}
