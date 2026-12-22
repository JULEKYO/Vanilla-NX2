/* SPDX-License-Identifier: GPL-2.0-only */
#define _POSIX_C_SOURCE 200809L
#include "qol_settings.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
int main(void){
 char d[]="/tmp/vanilla-qol-XXXXXX";assert(mkdtemp(d));assert(chdir(d)==0);
 QolSettings s;QolJournal j;
 assert(qol_load("qol",false,&s,&j)==QOL_LOAD_DEFAULT&&s.filter==QOL_SMOOTH&&s.fps==QOL_AUTO&&s.volume==100&&s.menu_music);
 assert(qol_load("qol",true,&s,&j)==QOL_LOAD_DEFAULT&&s.filter==QOL_SHARP);
 for(unsigned i=0;i<4;i++){qol_change(&s,QOL_CHANGE_FILTER);assert(s.filter==(i+1)%4);}
 qol_change(&s,QOL_CHANGE_FILTER);qol_change(&s,QOL_CHANGE_FILTER);assert(s.filter==QOL_BILINEAR);
 qol_change(&s,QOL_CHANGE_FPS);assert(s.fps==30);
 qol_change(&s,QOL_CHANGE_VOLUME);assert(s.volume==0);qol_change(&s,QOL_CHANGE_VOLUME);assert(s.volume==25);
 qol_change(&s,QOL_CHANGE_MENU_MUSIC);assert(!s.menu_music);
 assert(qol_save("qol",&s,&j));assert(qol_load("qol",true,&s,&j)==QOL_LOAD_CURRENT);
 assert(s.filter==QOL_BILINEAR&&s.fps==30&&s.volume==25&&!s.menu_music);
 QolSettings old=s;qol_change(&s,QOL_CHANGE_FILTER);qol_change(&s,QOL_CHANGE_FPS);assert(s.fps==60);
 assert(qol_save("qol",&s,&j));assert(qol_load("qol",true,&s,&j)==QOL_LOAD_CURRENT&&s.filter==QOL_BICUBIC&&s.fps==60);
 FILE*f=fopen(j.slot?"qol.b":"qol.a","wb");assert(f);fputs("torn",f);fclose(f);
 assert(qol_load("qol",true,&s,&j)==QOL_LOAD_CURRENT&&s.filter==old.filter&&s.fps==old.fps&&s.volume==old.volume&&!s.menu_music);
 s.volume=33;assert(!qol_save("qol",&s,&j));
 qol_change(&s,QOL_CHANGE_RESET);assert(qol_valid(&s)&&s.filter==QOL_SHARP&&s.fps==QOL_AUTO&&s.volume==100&&s.menu_music);
 assert(unlink("qol.a")==0);assert(unlink("qol.b")==0);
 QolJournal wrap={.slot=-1,.generation=UINT32_MAX-1u};assert(qol_save("wrap",&s,&wrap)&&wrap.generation==UINT32_MAX);
 qol_change(&s,QOL_CHANGE_FPS);assert(qol_save("wrap",&s,&wrap)&&wrap.generation==0);
 assert(qol_load("wrap",true,&s,&wrap)==QOL_LOAD_CURRENT&&wrap.generation==0&&s.fps==30);
 assert(mkdir(wrap.slot?"wrap.a.tmp":"wrap.b.tmp",0700)==0);
 qol_change(&s,QOL_CHANGE_FPS);assert(!qol_save("wrap",&s,&wrap));
 assert(qol_load("wrap",true,&s,&wrap)==QOL_LOAD_CURRENT&&s.fps==30);
 assert(rmdir(wrap.slot?"wrap.a.tmp":"wrap.b.tmp")==0);
 assert(unlink("wrap.a")==0&&unlink("wrap.b")==0);
 assert(chdir("/tmp")==0);assert(rmdir(d)==0);
 QolPacer p={0};uint64_t t=0;unsigned count=0;
 for(unsigned i=0;i<600;i++){
   t=(uint64_t)i*1000000/60;
   if(qol_frame_due(&p,30,t)){qol_frame_commit(&p,30,t);count++;}
 }
 assert(count==300);
 p=(QolPacer){0};count=0;
 for(unsigned i=0;i<610;i++){t=(uint64_t)i*1000000/61;if(qol_frame_due(&p,60,t)){qol_frame_commit(&p,60,t);count++;}}
 assert(count>=599&&count<=601);
 assert(qol_frame_due(&p,30,20000000));qol_frame_commit(&p,30,20000000);assert(!qol_frame_due(&p,30,20000001));
 assert(qol_frame_due(&p,0,20000001));
 int16_t pcm[]={-32768,-100,0,100,32767};qol_apply_volume(pcm,5,50);assert(pcm[0]==-16384&&pcm[1]==-50&&pcm[3]==50&&pcm[4]==16383);
 qol_apply_volume(pcm,5,0);for(int i=0;i<5;i++)assert(!pcm[i]);
 puts("PASS: QoL legacy filter migration, journal persistence/torn write, cycling/reset, 30/60 display pacing and signed volume");
}
