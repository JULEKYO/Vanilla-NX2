#define _POSIX_C_SOURCE 200809L
#include "lan_client.h"
#include <arpa/inet.h>
#include <assert.h>
#include <stdio.h>
#include <time.h>
static void nap(void){struct timespec t={.tv_nsec=2000000};nanosleep(&t,NULL);}
static uint32_t ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)(1000ull*t.tv_sec+t.tv_nsec/1000000u);}
int main(void){
 assert(lan_start(inet_addr("127.0.0.1")));
 uint32_t start=ms();LanInput in={0};
 while(lan_active()&&!lan_connected()&&ms()-start<3000){lan_update(ms(),&in,NULL);nap();}
 assert(lan_connected());
 // Legacy state remains exact old-format and no optional motion packet emitted.
 for(start=ms();ms()-start<100;){lan_update(ms(),&in,NULL);nap();}
 in.motion_report=true;in.motion_valid=true;in.motion_time_us=0x0102030405060708ull;
 in.buttons=0x1234;in.touching=true;in.touch_x=100;in.touch_y=200;
 in.accel[0]=-2048;in.accel[1]=1024;in.accel[2]=-500;
 in.gyro[0]=-1600;in.gyro[1]=3200;in.gyro[2]=-4800;
 for(start=ms();ms()-start<100;){lan_update(ms(),&in,NULL);nap();}
 in.motion_valid=false;
 for(start=ms();ms()-start<100;){lan_update(ms(),&in,NULL);nap();}
 lan_stop();puts("PASS: sent legacy, valid motion, and invalid motion states");
}
