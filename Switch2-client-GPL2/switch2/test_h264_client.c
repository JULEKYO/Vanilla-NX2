#define _POSIX_C_SOURCE 200809L
#include "lan_client.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <assert.h>
#include <time.h>
#include <string.h>
static FILE *out;
static unsigned frames,resets,configs;
static bool reorder;
static void config_(unsigned w,unsigned h,unsigned fps,unsigned codec,unsigned rate){
    assert(w==128&&h==72&&fps==10&&codec==2&&rate==0);configs++;
}
static void video_(const uint8_t*d,size_t n,unsigned codec){
    assert(codec==2&&n>=4);
    bool reset=lan_take_decoder_reset();
    assert(reset==(reorder?frames==0:(frames==0||frames==1||frames==3)));resets+=reset;
    if(out)assert(fwrite(d,1,n,out)==n);
    ++frames;
    if(!reorder&&frames==3)lan_h264_resync(); // simulated decoder error
}
static uint32_t ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)((uint64_t)t.tv_sec*1000+t.tv_nsec/1000000);}
int main(int argc,char **argv){
    assert(argc==2||argc==3);reorder=argc==3&&strcmp(argv[2],"reorder")==0;out=fopen(argv[1],"wb");assert(out);
    assert(lan_start(inet_addr("127.0.0.1")));
    LanCallbacks c={.config=config_,.video=video_};
    uint32_t start=ms();struct timespec sl={.tv_nsec=2000000};
    do{lan_update(ms(),NULL,&c);nanosleep(&sl,NULL);}while(lan_active()&&ms()-start<5000&&frames<(reorder?12u:6u));
    assert(configs==1&&frames==(reorder?12u:6u)&&resets==(reorder?1u:3u)&&lan_connected());
    LanStats stats=lan_get_stats();
    if(reorder){assert(stats.gaps==0&&stats.complete==12&&stats.reordered>=4);}
    else assert(stats.gaps>=1&&stats.wait_drop>=1&&stats.recoveries==3&&stats.decoder_errors==1);
    lan_stop();fclose(out);puts(reorder?"PASS: H264 cross-frame reorder, all AUs delivered, one initial decoder reset":"PASS: H264 capability, start gate, loss recovery, simulated decode error, three reset IDRs");
}
