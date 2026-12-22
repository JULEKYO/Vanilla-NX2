// SPDX-License-Identifier: GPL-2.0-only
#include "stream_clock.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 StreamClock c={0};uint32_t local;
 assert(!stream_clock_capture(&c,1,1,&local));
 assert(stream_clock_sample(&c,1000,5010,1020));assert(c.best_rtt==20&&c.server_minus_client==4000);
 assert(stream_clock_capture(&c,5020,1040,&local)&&local==1020);
 assert(stream_clock_sample(&c,2000,6050,2100)&&c.best_rtt==20);
 assert(!stream_clock_sample(&c,1,100,1002));
 assert(stream_clock_sample(&c,UINT32_MAX-3,100,4));assert(c.best_rtt==8);
 assert(stream_clock_capture(&c,101,6,&local)&&local==1);
 assert(!stream_clock_capture(&c,100,60005,&local));
 puts("PASS: minimum-RTT clock offset, invalid/missing samples and 32-bit wrap");
}
