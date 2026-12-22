#define _POSIX_C_SOURCE 200809L
#include "lan_client.h"
#include <arpa/inet.h>
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
static atomic_bool running;
static unsigned frames;
static uint32_t ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)((uint64_t)t.tv_sec*1000+t.tv_nsec/1000000);}
static void *poller(void *unused){
    (void)unused;unsigned x=0;struct timespec sl={.tv_nsec=4000000};
    while(atomic_load(&running)){
        LanInput in={.buttons=1,.touching=true,.touch_x=x++%4096,.touch_y=2500};
        lan_input_tick(ms(),&in);nanosleep(&sl,NULL);
    }
    return NULL;
}
static void video_(const uint8_t*d,size_t n,unsigned codec){
    assert(codec==0&&n>=4&&d[0]==0xff);++frames;
    struct timespec stall={.tv_nsec=650000000};nanosleep(&stall,NULL);
}
int main(void){
    assert(lan_start(inet_addr("127.0.0.1")));
    lan_enable_external_input(true);atomic_store(&running,true);
    pthread_t th;assert(pthread_create(&th,NULL,poller,NULL)==0);
    LanCallbacks c={.video=video_};uint32_t start=ms();struct timespec sl={.tv_nsec=2000000};
    do{lan_update(ms(),NULL,&c);nanosleep(&sl,NULL);}while(lan_active()&&ms()-start<5000&&!frames);
    assert(frames==1&&lan_connected());
    // Exercise closing the socket while independent polling is still running.
    lan_stop();atomic_store(&running,false);assert(pthread_join(th,NULL)==0);
    assert(!lan_active());puts("PASS: external poller while main video callback stalls, synchronized socket stop");
}
