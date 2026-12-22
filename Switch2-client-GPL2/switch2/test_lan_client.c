#define _POSIX_C_SOURCE 200809L
#include "lan_client.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>
static unsigned videos,audios,configs,errors;
static void status_cb(const char*s){printf("status %s\n",s);if(strstr(s,"timed out"))errors++;}
static void config_cb(unsigned w,unsigned h,unsigned fps,unsigned codec,unsigned rate){assert(w>0&&h>0&&fps>0);printf("config %ux%u %u %u %u\n",w,h,fps,codec,rate);configs++;}
static void video_cb(const uint8_t*d,size_t n,unsigned codec){assert(n>0&&d);if(codec==0)assert(d[0]==0xff&&d[n-1]==0xd9);printf("video bytes %zu codec %u\n",n,codec);videos++;}
static void audio_cb(const int16_t*d,size_t n,unsigned rate){assert(n==8&&rate==48000&&d[0]==1234&&d[1]==-5678&&d[2]==32767&&d[3]==-32768);audios++;}
static uint32_t ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)((uint64_t)t.tv_sec*1000+t.tv_nsec/1000000);}
int main(int argc,char **argv){
 int sim=argc>1&&!strcmp(argv[1],"sim");assert(!lan_start(inet_addr("8.8.8.8")));assert(lan_start(inet_addr("127.0.0.1")));
 LanInput in={.buttons=0x1052,.lx=-12345,.ly=23456,.rx=123,.ry=-456,.touching=true,.touch_x=1023,.touch_y=4095};
 LanCallbacks c={status_cb,config_cb,video_cb,audio_cb};uint32_t start=ms();
 struct timespec sl={.tv_nsec=2000000};
 do{lan_update(ms(),&in,&c);nanosleep(&sl,NULL);}while(lan_active()&&ms()-start<(sim?2000:5000)&&!(lan_connected()&&videos>=2&&(sim||audios>=1)));
 assert(configs>=1&&videos>=2&&(sim||audios>=1));assert(lan_connected());lan_stop();assert(!lan_active());printf("PASS: %u frames, %u audio, %u configs\n",videos,audios,configs);
 return 0;
}
