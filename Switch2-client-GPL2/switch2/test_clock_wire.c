#define _POSIX_C_SOURCE 200809L
#include "lan_client.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <assert.h>
#include <time.h>
static unsigned frames;
static uint32_t ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)((uint64_t)t.tv_sec*1000+t.tv_nsec/1000000);}
static void video(const uint8_t*d,size_t n,unsigned codec){
 assert(codec==0&&n==4&&d[0]==0xff);LanStats s=lan_get_stats();
 assert(s.clock_valid&&s.capture_valid&&s.stream_rtt_ms<100);
 int32_t age=(int32_t)(ms()-s.capture_local_ms);assert(age>=0&&age<250);
 printf("PASS: negotiated PONG, mapped video capture age %dms, RTT %ums\n",age,s.stream_rtt_ms);frames++;
}
int main(void){
 assert(lan_start(inet_addr("127.0.0.1")));LanCallbacks c={.video=video};
 uint32_t start=ms();struct timespec sl={.tv_nsec=2000000};
 while(lan_active()&&ms()-start<5000&&!frames){lan_update(ms(),NULL,&c);nanosleep(&sl,NULL);}
 assert(frames==1);lan_stop();
}
