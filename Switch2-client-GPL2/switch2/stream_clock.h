/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VANILLA_STREAM_CLOCK_H
#define VANILLA_STREAM_CLOCK_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { bool valid; uint32_t best_rtt, updated; int32_t server_minus_client; } StreamClock;
/* 32-bit modular monotonic clocks, not wall clocks. Server response timestamp
   should be taken after receive but immediately before transmit. */
static inline bool stream_clock_sample(StreamClock *c,uint32_t sent,uint32_t server,uint32_t received){
 uint32_t rtt=received-sent;
 if(rtt>1000u)return false;
 if(!c->valid||received-c->updated>30000u||rtt<=c->best_rtt){
   c->valid=true;c->best_rtt=rtt;c->updated=received;
   c->server_minus_client=(int32_t)(server-(sent+rtt/2u));
 }
 return true;
}
static inline bool stream_clock_capture(const StreamClock*c,uint32_t server_capture,uint32_t now,uint32_t*local_capture){
 if(!c->valid||now-c->updated>60000u)return false;
 uint32_t local=server_capture-(uint32_t)c->server_minus_client;
 int32_t age=(int32_t)(now-local);
 /* A small negative age can result from path asymmetry/clock uncertainty. */
 if(age< -100||age>60000)return false;
 *local_capture=local;return true;
}
#endif
