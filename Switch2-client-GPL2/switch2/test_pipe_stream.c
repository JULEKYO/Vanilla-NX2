/* SPDX-License-Identifier: GPL-2.0-only
 * Local Pipe connection + input/audio transport, not RF authentication. */
#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "vanilla.h"
#include "util.h"
#include "pipe_motion.h"
#include "motion_sensor.h"
#include "audio_jitter.h"
#include <math.h>
#include "../pipe/protocol/vanilla_pipe_protocol.h"
static int cmd,hid;
static int sock(unsigned port){
 int fd=socket(AF_INET,SOCK_DGRAM,0);assert(fd>=0);
 struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
 assert(bind(fd,(void*)&a,sizeof a)==0);
 struct timeval t={.tv_sec=8};assert(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t)==0);return fd;
}
static void *peer(void *unused){
 (void)unused;
 struct sockaddr_in from;socklen_t sz=sizeof from;
 vanilla_pipe_command_t c;
 assert(recvfrom(cmd,&c,sizeof c,0,(void*)&from,&sz)==sizeof c);
 assert(c.control_code==VANILLA_PIPE_CC_CONNECT&&c.connection.bssid.bssid[0]==42&&c.connection.psk.psk[0]==7);
 unsigned char ack=VANILLA_PIPE_CC_BIND_ACK;
 assert(sendto(cmd,&ack,1,0,(void*)&from,sz)==1);
 ack=VANILLA_PIPE_CC_CONNECTED;assert(sendto(cmd,&ack,1,0,(void*)&from,sz)==1);
 assert(recvfrom(cmd,&c,sizeof c,0,(void*)&from,&sz)==1&&c.control_code==VANILLA_PIPE_CC_UNBIND);
 return NULL;
}
static int32_t s24(const unsigned char *p){
 uint32_t v=p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16);
 return (v&0x800000)?(int32_t)(v|0xff000000u):(int32_t)v;
}
static int16_t s16(const unsigned char *p){return (int16_t)(p[0]|((uint16_t)p[1]<<8));}
static void check_motion(bool enabled){
 unsigned char b[512];
 const int expected[6]={7845,3922,-1961,5775,11550,-23100};
 for(int tries=0;tries<100;tries++){
   ssize_t r=recv(hid,b,sizeof b,0);assert(r==128);
   int v[]={s16(b+15),s16(b+17),s16(b+19),s24(b+21),s24(b+24),s24(b+27)};
   bool ok=true;
   for(int i=0;i<6;i++)if(abs(v[i]-(enabled?expected[i]:0))>1)ok=false;
   if(ok)return;
 }
 assert(!"motion sample not observed on UDP HID wire");
}
static uint16_t get_input(void){
 unsigned char b[512];
 ssize_t r=recv(hid,b,sizeof b,0);assert(r>4);
 return (uint16_t)((b[2]<<8)|b[3]);
}
/* Actual legacy GamePad video envelope, not real H264 picture data. */
static void video_send(unsigned seq,unsigned flags,bool idr,unsigned declared,const uint8_t *payload,size_t n){
 assert(n<=2047&&declared<=2047&&seq<1024);
 uint8_t b[16+2047]={0};
 uint16_t w0=(uint16_t)(reverse_bits(seq,10)<<6),w1=(uint16_t)(flags|(reverse_bits(declared,11)<<5));
 b[0]=(uint8_t)reverse_bits(w0&255,8);b[1]=(uint8_t)reverse_bits(w0>>8,8);
 b[2]=(uint8_t)reverse_bits(w1&255,8);b[3]=(uint8_t)reverse_bits(w1>>8,8);
 if(idr)b[8]=0x80;
 if(n)memcpy(b+16,payload,n);
 struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(PORT_VID),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
 assert(sendto(cmd,b,16+n,0,(void*)&a,sizeof a)==(ssize_t)(16+n));
}
static void no_video(void){
 for(unsigned i=0;i<120;i++){
   vanilla_event_t e;while(vanilla_poll_event(&e)){assert(e.type!=VANILLA_EVENT_VIDEO);vanilla_free_event(&e);}
   usleep(1000);
 }
}
static void expect_idr(void){
 uint8_t expected[512];size_t prefix=vanilla_generate_h264_header(expected,sizeof expected);
 const uint8_t tail[]={0,0,0,1,0x25,0xb8,4,0xff,0x11,0x22,0x33,0x44};
 assert(prefix+sizeof tail<=sizeof expected);memcpy(expected+prefix,tail,sizeof tail);
 for(unsigned i=0;i<500;i++){
   vanilla_event_t e;while(vanilla_poll_event(&e)){
     if(e.type==VANILLA_EVENT_VIDEO){assert(e.size==prefix+sizeof tail&&!memcmp(e.data,expected,e.size));vanilla_free_event(&e);return;}
     vanilla_free_event(&e);
   }
   usleep(1000);
 }
 assert(!"expected multipart IDR not emitted");
}
/* Exact previous native assembler limit: 42000 raw payload bytes.
 * All zeros force worst-case Annex B emulation prevention expansion. */
static void max_video(void){
 uint8_t expected[65536],zeros[2047]={0};size_t n=vanilla_generate_h264_header(expected,sizeof expected);
 const uint8_t slice[]={0,0,0,1,0x25,0xb8,4,0xff};memcpy(expected+n,slice,sizeof slice);n+=sizeof slice;
 expected[n++]=0;expected[n++]=0;
 for(unsigned k=2;k<42000;k++){
   if(expected[n-2]==0&&expected[n-1]==0)expected[n++]=3;
   expected[n++]=0;
 }
 assert(n<sizeof expected);
 for(unsigned k=0;k<21;k++){
   unsigned bytes=k==20?1060:2047;video_send(200+k,k==0?2:(k==20?8:0),true,bytes,zeros,bytes);
 }
 for(unsigned i=0;i<500;i++){
   vanilla_event_t e;while(vanilla_poll_event(&e)){
     if(e.type==VANILLA_EVENT_VIDEO){assert(e.size==n&&!memcmp(e.data,expected,n));vanilla_free_event(&e);return;}
     vanilla_free_event(&e);
   }
   usleep(1000);
 }
 assert(!"valid 42000-byte IDR not emitted");
}
int main(void){
 cmd=sock(VANILLA_PIPE_CMD_SERVER_PORT);hid=sock(PORT_HID-100);
 vanilla_bssid_t bssid={.bssid={42}};vanilla_psk_t psk={.psk={7}};
 for(int j=0;j<2;j++){
   pthread_t t;assert(pthread_create(&t,NULL,peer,NULL)==0);
   /* stale state entering a new session must never become first packet */
   vanilla_set_button(VANILLA_BTN_A,1);vanilla_set_touch(100,100);
   assert(vanilla_start(htonl(INADDR_LOOPBACK),bssid,psk)==VANILLA_SUCCESS);
   vanilla_event_t e;int st=0;
   assert(vanilla_wait_event(&e)&&e.type==VANILLA_EVENT_ERROR&&e.size==sizeof st);
   memcpy(&st,e.data,sizeof st);vanilla_free_event(&e);assert(st==VANILLA_ERR_CONNECTED);
   assert(get_input()==0);
   const uint8_t first[]={0x11,0x22},last_fragment[]={0x33,0x44};
   /* First packet in a new session cannot finish a previous partial frame. */
   if(j) {video_send(10,8,false,2,last_fragment,2);no_video();}
   /* UDP datagram is one byte shorter than its advertised payload. */
   video_send(1,2|8,true,2,first,1);no_video();
   /* Wrap 10-bit sequence counter. Only first fragment announces IDR. */
   video_send(1022,2,true,2,first,2);video_send(0,8,false,1,last_fragment+1,1);
   video_send(1023,0,false,1,last_fragment,1);expect_idr();
   /* Repeated orphan end cannot replay a completed frame. */
   video_send(0,8,false,2,last_fragment,2);no_video();
   max_video();
   /* Bound frame memory under a large incomplete assembly. The next IDR
      must recover after exceeding the 42000-byte pool. */
   uint8_t large[2047];memset(large,0x55,sizeof large);
   for(unsigned k=0;k<21;k++)video_send(20+k,k==0?2:(k==20?8:0),k==0,sizeof large,large,sizeof large);
   no_video();
   video_send(50,2,true,2,first,2);video_send(51,8,false,2,last_fragment,2);expect_idr();
   /* Leave a partial frame for the next reconnect. */
   video_send(9,2,true,2,first,2);no_video();
   /* The intentional waits queued neutral HID reports; drain old snapshots. */
   {uint8_t stale[512];while(recv(hid,stale,sizeof stale,MSG_DONTWAIT)>0){}}
   vanilla_set_button(VANILLA_BTN_A,1);
   uint16_t held=0;for(int tries=0;tries<100&&!held;tries++)held=get_input();
   assert(held==0x8000);
   LanInput motion={0};
   const float accel[]={0.5f,-0.25f, -1.0f},gyro[]={0.25f,-0.5f,0.125f};
   assert(motion_convert_sample(accel,gyro,1,&motion));
   pipe_motion_submit(&motion);
   check_motion(true);
   motion.motion_valid=false;pipe_motion_submit(&motion);check_motion(false);
   struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(PORT_AUD),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
   unsigned char pcm[8+AJ_BYTES]={0};
   pcm[2]=(AJ_BYTES>>8)&255;pcm[3]=AJ_BYTES&255;
   for(unsigned k=8;k<sizeof pcm;k++)pcm[k]=(unsigned char)(k*17u);
   AudioJitter jitter;aj_reset(&jitter);
   assert(sendto(cmd,pcm,sizeof pcm,0,(void*)&a,sizeof a)==sizeof pcm);
   bool audio=false;
   for(int tries=0;tries<8&&!audio;tries++){
      assert(vanilla_wait_event(&e));
      if(e.type==VANILLA_EVENT_AUDIO){assert(e.size==AJ_BYTES&&!memcmp(e.data,pcm+8,AJ_BYTES));
         aj_push(&jitter,e.data,e.size,1,false,0);assert(aj_count(&jitter)==1);
         assert(!memcmp(aj_slot(&jitter,0)->pcm,pcm+8,AJ_BYTES));audio=true;}
      vanilla_free_event(&e);
   }
   assert(audio);motion.motion_valid=true;pipe_motion_submit(&motion);check_motion(true);
   vanilla_stop();assert(!pthread_join(t,NULL));
   /* Stop emits a final best-effort neutral packet, before sockets close. */
   unsigned char d[512];ssize_t n;uint16_t last=0xffff;unsigned count=0;
   while((n=recv(hid,d,sizeof d,MSG_DONTWAIT))>0){assert(n==128);last=(uint16_t)((d[2]<<8)|d[3]);count++;}
   assert(count>0&&last==0&&(errno==EAGAIN||errno==EWOULDBLOCK));
   for(unsigned k=15;k<30;k++) assert(d[k]==0);
 }
 close(cmd);close(hid);
 puts("PASS: Pipe connect/controls/6-axis/PCM, truncated and orphan video rejection, out-of-order wrap multipart IDR, bounded recovery, neutral stop/reconnect twice");
}
