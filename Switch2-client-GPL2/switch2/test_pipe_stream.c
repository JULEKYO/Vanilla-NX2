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
   /* Synthetic Wii U-style IDR envelope validates exact assembled Annex B bytes;
    * not a decodable picture or real RF. */
   unsigned char video[20]={0};
   uint16_t w0=(uint16_t)(reverse_bits(1,10)<<6),w1=(uint16_t)(2|8|(reverse_bits(4,11)<<5));
   video[0]=(unsigned char)reverse_bits(w0&255,8);video[1]=(unsigned char)reverse_bits(w0>>8,8);
   video[2]=(unsigned char)reverse_bits(w1&255,8);video[3]=(unsigned char)reverse_bits(w1>>8,8);
   video[8]=0x80;video[16]=0x11;video[17]=0x22;video[18]=0x33;video[19]=0x44;
   a.sin_port=htons(PORT_VID);
   assert(sendto(cmd,video,sizeof video,0,(void*)&a,sizeof a)==sizeof video);
   bool audio=false,got_video=false;
   for(int tries=0;tries<12&&!(audio&&got_video);tries++){
      assert(vanilla_wait_event(&e));
      if(e.type==VANILLA_EVENT_AUDIO){assert(e.size==AJ_BYTES&&!memcmp(e.data,pcm+8,AJ_BYTES));
         aj_push(&jitter,e.data,e.size,1,false,0);assert(aj_count(&jitter)==1);
         assert(!memcmp(aj_slot(&jitter,0)->pcm,pcm+8,AJ_BYTES));audio=true;}
      if(e.type==VANILLA_EVENT_VIDEO){
         uint8_t expected[512];size_t prefix=vanilla_generate_h264_header(expected,sizeof expected);
         const uint8_t slice_and_payload[]={0,0,0,1,0x25,0xb8,4,0xff,0x11,0x22,0x33,0x44};
         assert(prefix+sizeof slice_and_payload<=sizeof expected);
         memcpy(expected+prefix,slice_and_payload,sizeof slice_and_payload);
         assert(e.size==prefix+sizeof slice_and_payload&&!memcmp(e.data,expected,e.size));
         got_video=true;
      }
      vanilla_free_event(&e);
   }
   assert(audio&&got_video);motion.motion_valid=true;pipe_motion_submit(&motion);check_motion(true);
   vanilla_stop();assert(!pthread_join(t,NULL));
   /* Stop emits a final best-effort neutral packet, before sockets close. */
   unsigned char d[512];ssize_t n;uint16_t last=0xffff;unsigned count=0;
   while((n=recv(hid,d,sizeof d,MSG_DONTWAIT))>0){assert(n==128);last=(uint16_t)((d[2]<<8)|d[3]);count++;}
   assert(count>0&&last==0&&(errno==EAGAIN||errno==EWOULDBLOCK));
   for(unsigned k=15;k<30;k++) assert(d[k]==0);
 }
 close(cmd);close(hid);
 puts("PASS: Pipe connect/controls/6-axis wire/PCM jitter/exact Annex B bytes/neutral stop/reconnect twice");
}
