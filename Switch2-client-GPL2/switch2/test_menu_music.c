// SPDX-License-Identifier: GPL-2.0-only
#include "menu_music.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
int main(void){
 int16_t buf[4096];
 assert(!menu_music_read(buf,2048));assert(menu_music_open());assert(menu_music_open());
 long long count=0;int peak=0;long double energy=0;
 // Decode full 177.888-second track plus 1.6 sec into next loop.
 for(int i=0;i<4208;i++){
   size_t n=menu_music_read(buf,2048);assert(n==2048);count+=n;
   for(size_t j=0;j<2*n;j++){int x=buf[j];if(abs(x)>peak)peak=abs(x);energy+=(long double)x*x;}
 }
 assert(peak>2000&&peak<22000&&energy>0);
 menu_music_close();assert(!menu_music_read(buf,2048));assert(menu_music_open());
 assert(menu_music_read(buf,2048)==2048);menu_music_close();
 printf("OK: %lld stereo frames incl. EOF loop and close/reopen; peak %d\n",count,peak);
}
