/* SPDX-License-Identifier: GPL-2.0-only
 * Original code implementing the public WSU1 packet specification, not upstream source.
 * UDP transport interoperates with the Wii U side plugins over a trusted private LAN.
 */
#include "lan_client.h"
#include "stream_clock.h"
#ifdef __SWITCH__
#include <switch.h>
#endif
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <pthread.h>

#define PORT_INPUT 4404
#define PORT_STREAM 4406
#define SLICE 1200u
#define SLICES 768u
#define FRAME_SLOTS 3u
#define MAX_FRAME (SLICE*SLICES)
#define RX_LIMIT 256u
#define DEAD_MS 5000u
#define RETRY_MS 1000u
#define JOY_MS 8u
#define H264_REORDER_MS 8u

enum { HELLO=1,HELLO_ACK=2,CONFIG=3,VIDEO=4,AUDIO=5,INPUT_BUNDLE=7,PING=9,PONG=10,BYE=11,MOTION=13,AUDIO_INDEXED=14 };
typedef struct { bool active; uint32_t id,stamp,ready_stamp,capture_stamp; uint16_t count,received; uint8_t *bytes; uint16_t lengths[SLICES]; uint8_t seen[SLICES]; } Pending;
typedef struct { int fd; bool ack; uint32_t last_rx,last_hello,last_ping; uint16_t seq; } Endpoint;
static Endpoint e[2]={{.fd=-1},{.fd=-1}};
static Pending pending[FRAME_SLOTS];
static uint8_t *merged;
static bool active,clocked,online,configured,have_delivered,h264_wait_idr,h264_reset_decoder;
static uint32_t started,last_input,delivered;
static pthread_mutex_t input_mutex=PTHREAD_MUTEX_INITIALIZER;
static bool external_input;
static unsigned width,height,fps,codec,rate;
static uint8_t *pkt;
static LanStats stats;
static StreamClock stream_clock;
static uint16_t get16(const uint8_t *p){return (uint16_t)(((uint16_t)p[0]<<8)|p[1]);}
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static void put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}
static void put64(uint8_t *p,uint64_t v){put32(p,(uint32_t)(v>>32));put32(p+4,(uint32_t)v);}
static bool newer(uint32_t a,uint32_t b){return (int32_t)(a-b)>0;}
static void notify(const LanCallbacks *cb,const char *s){if(cb&&cb->status)cb->status(s);}
static bool private_ip(uint32_t addr){uint32_t p=ntohl(addr);
#if defined(LAN_HOST_TEST) && !defined(__SWITCH__)
 if(p==0x7f000001u)return true;
#endif
 return (p>>24)==10||(p>>20)==0xac1||(p>>16)==0xc0a8; }
static int endpoint(uint32_t ip,unsigned port){
 int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(fd<0)return -1;
 struct sockaddr_in sa={0};sa.sin_family=AF_INET;sa.sin_port=htons(port);sa.sin_addr.s_addr=ip;
 if(connect(fd,(struct sockaddr*)&sa,sizeof(sa))<0||fcntl(fd,F_SETFL,O_NONBLOCK)<0){close(fd);return -1;}
 int n=512*1024;
 int set_err=setsockopt(fd,SOL_SOCKET,SO_RCVBUF,&n,sizeof n)<0?errno:0;
 if(port==PORT_STREAM){
  stats.stream_rcvbuf_requested=(uint32_t)n;stats.stream_rcvbuf_set_error=set_err;
  int actual=0;socklen_t actual_size=sizeof actual;
  if(getsockopt(fd,SOL_SOCKET,SO_RCVBUF,&actual,&actual_size)<0)stats.stream_rcvbuf_get_error=errno;
  else if(actual_size==sizeof actual&&actual>0)stats.stream_rcvbuf_actual=(uint32_t)actual;
 }
 return fd;
}
static void tx_unlocked(Endpoint *p,unsigned kind,const uint8_t *payload,size_t n){
 if(p->fd<0||n>128)return;
 uint8_t dat[136];memcpy(dat,"WSU1",4);dat[4]=1;dat[5]=kind;put16(dat+6,p->seq++);
 if(n)memcpy(dat+8,payload,n);
 (void)send(p->fd,dat,n+8,0);
}
static void tx(Endpoint *p,unsigned kind,const uint8_t *payload,size_t n){
 if(p==&e[0])pthread_mutex_lock(&input_mutex);
 tx_unlocked(p,kind,payload,n);
 if(p==&e[0])pthread_mutex_unlock(&input_mutex);
}
bool lan_start(uint32_t address_be){
 lan_stop();memset(&stats,0,sizeof stats);memset(&stream_clock,0,sizeof stream_clock);if(!private_ip(address_be))return false;
 merged=malloc(MAX_FRAME);pkt=malloc(65536);
 if(!merged||!pkt)goto fail;
 for(unsigned i=0;i<FRAME_SLOTS;i++){pending[i].bytes=malloc(MAX_FRAME);if(!pending[i].bytes)goto fail;}
 pthread_mutex_lock(&input_mutex);e[0].fd=endpoint(address_be,PORT_INPUT);pthread_mutex_unlock(&input_mutex);e[1].fd=endpoint(address_be,PORT_STREAM);
 if(e[0].fd<0||e[1].fd<0)goto fail;
 active=true;return true;
 fail:lan_stop();return false;
}
/* Input endpoint mutex must be held by the caller. */
static void send_input(uint32_t now,const LanInput *in){
 uint8_t b[31]={0};put32(b,now);b[4]=1;b[5]=0; /* full state, player one */
 b[6]=(in&&in->touching?1:0)|(in&&in->motion_valid?2:0);put32(b+7,in?in->buttons:0);
 put16(b+11,in?(uint16_t)in->lx:0);put16(b+13,in?(uint16_t)in->ly:0);put16(b+15,in?(uint16_t)in->rx:0);put16(b+17,in?(uint16_t)in->ry:0);
 put16(b+21,in&&in->touching&&in->touch_x<=4095?in->touch_x:0xffff);put16(b+23,in&&in->touching&&in->touch_y<=4095?in->touch_y:0xffff);
 if(in&&in->motion_valid)for(unsigned j=0;j<3;j++)put16(b+25+2*j,(uint16_t)in->gyro[j]);
 tx_unlocked(&e[0],INPUT_BUNDLE,b,sizeof b);
 /* Do not alter the legacy 31-byte input payload or HELLO semantics.
  * Optional extension is sent in Cemu and Wii U LAN modes; older peers ignore it. */
 if(in&&in->motion_report){
  uint8_t m[22]={0};m[0]=0;m[1]=in->motion_valid?1:0;
  if(in->motion_valid){put64(m+2,in->motion_time_us);
   for(unsigned j=0;j<3;j++){put16(m+10+2*j,(uint16_t)in->accel[j]);put16(m+16+2*j,(uint16_t)in->gyro[j]);}
  }
  tx_unlocked(&e[0],MOTION,m,sizeof m);
 }
}
void lan_enable_external_input(bool enabled){
 pthread_mutex_lock(&input_mutex);external_input=enabled;pthread_mutex_unlock(&input_mutex);
}
static void input_tick(uint32_t now,const LanInput *in,bool worker){
 pthread_mutex_lock(&input_mutex);
 if(e[0].fd>=0&&e[0].ack&&worker==external_input&&now-last_input>=JOY_MS){
  last_input=now;send_input(now,in);
 }
 pthread_mutex_unlock(&input_mutex);
}
void lan_input_tick(uint32_t now,const LanInput *in){input_tick(now,in,true);}
void lan_stop(void){
 pthread_mutex_lock(&input_mutex);
 external_input=false;
 if(active&&e[0].ack)send_input(last_input,NULL);
 if(e[0].fd>=0){uint8_t bye=0;if(active)tx_unlocked(&e[0],BYE,&bye,1);close(e[0].fd);}
 memset(&e[0],0,sizeof e[0]);e[0].fd=-1;last_input=0;
 pthread_mutex_unlock(&input_mutex);
 if(e[1].fd>=0){uint8_t bye=0;if(active)tx_unlocked(&e[1],BYE,&bye,1);close(e[1].fd);}
 memset(&e[1],0,sizeof e[1]);e[1].fd=-1;
 for(unsigned i=0;i<FRAME_SLOTS;i++){free(pending[i].bytes);memset(&pending[i],0,sizeof pending[i]);}
 free(merged);merged=NULL;free(pkt);pkt=NULL;active=clocked=online=configured=have_delivered=false;started=delivered=0;width=height=fps=codec=rate=0;h264_wait_idr=true;h264_reset_decoder=false;
}
bool lan_active(void){return active;}
bool lan_connected(void){return online;}
LanStats lan_get_stats(void){return stats;}
void lan_h264_require_idr(void){if(codec==2){h264_wait_idr=true;h264_reset_decoder=false;}}
void lan_h264_resync(void){if(codec==2){stats.decoder_errors++;lan_h264_require_idr();}}
bool lan_take_decoder_reset(void){bool reset=h264_reset_decoder;h264_reset_decoder=false;return reset;}
/* Validate the Annex-B envelope and find a self-contained recovery point.
 * SPS and PPS must precede an IDR within the same complete access unit.
 * Emulation prevention means 00 00 01 cannot occur inside a conformant NAL. */
static bool h264_access_unit(const uint8_t *d,size_t size,bool *recovery){
 bool vcl=false,sps=false,pps=false,idr=false;
 size_t pos=0;unsigned nals=0;
 *recovery=false;
 while(pos<size){
  size_t zeros=0;
  while(pos<size&&d[pos]==0){++pos;++zeros;}
  if(zeros<2||pos>=size||d[pos]!=1||++pos>=size)return false;
  unsigned hdr=d[pos++],type=hdr&31;
  if((hdr&128)||type==0||type>23)return false;
  if(type==7)sps=true;
  else if(type==8)pps=true;
  else if(type==5){vcl=true;if(sps&&pps)idr=true;}
  else if(type>=1&&type<=4)vcl=true;
  ++nals;
  /* Advance to the next start code, not beyond the end of the received AU. */
  while(pos<size){
   if(d[pos]==0){
    size_t i=pos;while(i<size&&d[i]==0)++i;
    if(i==size){pos=size;break;}
    if(i-pos>=2&&d[i]==1)break;
    pos=i;
   }else ++pos;
  }
 }
 *recovery=idr;
 return nals&&vcl;
}

static void retire(Pending*p){
 if(p->active&&p->received<p->count)stats.incomplete++;
 p->active=false;
}
static void deliver_slot(Pending *slot,uint32_t now,const LanCallbacks *cb){
 uint32_t id=slot->id;
 size_t size=0;
 for(unsigned i=0;i<slot->count;i++){memcpy(merged+size,slot->bytes+i*SLICE,slot->lengths[i]);size+=slot->lengths[i];}
 bool output=true;
 if(codec==0){if(size<4||merged[0]!=0xff||merged[1]!=0xd8||merged[size-2]!=0xff||merged[size-1]!=0xd9){stats.bad++;slot->active=false;return;}}
 else if(codec==1){if(size!=(size_t)width*height*3){stats.bad++;slot->active=false;return;}}
 if(have_delivered&&id!=delivered+1u){
  stats.gaps++;stats.missing_ids+=id-delivered-1u;
  if(codec==2)h264_wait_idr=true;
 }
 if(codec==2){
  bool recovery=false;
  if(!h264_access_unit(merged,size,&recovery)){stats.bad++;h264_wait_idr=true;output=false;}
  else if(h264_wait_idr){
   if(!recovery){stats.wait_drop++;output=false;}
   else{stats.recoveries++;h264_wait_idr=false;h264_reset_decoder=true;}
  }
 }
 delivered=id;have_delivered=true;
 for(unsigned i=0;i<FRAME_SLOTS;i++)if(pending[i].active&&!newer(pending[i].id,delivered))retire(&pending[i]);
 if(output&&cb&&cb->video){
  stats.capture_valid=stream_clock_capture(&stream_clock,slot->capture_stamp,now,&stats.capture_local_ms);
  cb->video(merged,size,codec);
 }
}
/* H264 predictions depend on in-order AUs. If n+1 completes before n,
 * hold it for only 8ms (in-order frames are never delayed). A genuine gap
 * still triggers IDR recovery. The existing bounded slots prevent buildup. */
static void drain_h264(uint32_t now,const LanCallbacks *cb,bool force){
 if(codec!=2)return;
 for(;;){
  Pending *first=NULL;
  for(unsigned i=0;i<FRAME_SLOTS;i++){
   Pending*p=&pending[i];
   if(p->active&&p->received==p->count&&(!first||newer(first->id,p->id)))first=p;
  }
  if(!first)return;
  if(have_delivered&&!h264_wait_idr&&first->id!=delivered+1u&&!force&&now-first->ready_stamp<H264_REORDER_MS)return;
  // An expected AU that completed before an already-ready newer AU
  // represents ordinary cross-frame reordering successfully recovered.
  if(have_delivered&&first->id==delivered+1u){
   for(unsigned i=0;i<FRAME_SLOTS;i++)if(pending[i].active&&pending[i].received==pending[i].count&&newer(pending[i].id,first->id)&&
      (int32_t)(first->ready_stamp-pending[i].ready_stamp)>=0){stats.reordered++;break;}
  }
  deliver_slot(first,now,cb);
 }
}
static void ingest_video(const uint8_t *b,size_t n,uint32_t now,const LanCallbacks *cb){
 if(!configured||n<15)return;
 uint32_t id=get32(b);unsigned at=get16(b+9),total=get16(b+11),len=get16(b+13);
 if(!total||total>SLICES||at>=total||!len||len>SLICE||n!=15+len){stats.bad++;return;}
 if(have_delivered&&!newer(id,delivered)){stats.late_fragments++;return;}
 Pending *slot=NULL;
 for(unsigned i=0;i<FRAME_SLOTS;i++)if(pending[i].active&&pending[i].id==id){slot=&pending[i];break;}
 if(!slot){for(unsigned i=0;i<FRAME_SLOTS;i++)if(!pending[i].active){slot=&pending[i];break;}}
 if(!slot&&codec==2){
  drain_h264(now,cb,false);
  if(have_delivered&&!newer(id,delivered)){stats.late_fragments++;return;}
  for(unsigned i=0;i<FRAME_SLOTS;i++)if(!pending[i].active){slot=&pending[i];break;}
 }
 if(!slot){
  slot=&pending[0];for(unsigned i=1;i<FRAME_SLOTS;i++)if(newer(slot->id,pending[i].id))slot=&pending[i];
  if(!newer(id,slot->id)){stats.late_fragments++;return;}
  // If all slots remain occupied, free the oldest to bound latency/memory.
  retire(slot);
 }
 if(!slot->active||slot->id!=id){slot->active=true;slot->id=id;slot->count=total;slot->received=0;slot->stamp=now;slot->ready_stamp=0;slot->capture_stamp=get32(b+4);memset(slot->seen,0,sizeof slot->seen);}
 if(slot->count!=total){stats.bad++;return;}
 if(slot->seen[at]){stats.late_fragments++;return;}
 memcpy(slot->bytes+at*SLICE,b+15,len);slot->lengths[at]=len;slot->seen[at]=1;slot->received++;
 if(slot->received!=slot->count)return;
 stats.complete++;slot->ready_stamp=now;
 if(codec==2)drain_h264(now,cb,false);else deliver_slot(slot,now,cb);
}
static bool audio_indexed;
static uint32_t audio_frame_index;
bool lan_audio_index(uint32_t *frame_index){if(audio_indexed&&frame_index)*frame_index=audio_frame_index;return audio_indexed;}
static bool recv_one(unsigned i,uint32_t now,const LanCallbacks *cb){
 Endpoint *p=&e[i];ssize_t n=recv(p->fd,pkt,65536,0);
 if(n<0){
  if(i==1&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)stats.stream_recv_errors++;
  return false;
 }
 if(n<8||memcmp(pkt,"WSU1",4)||pkt[4]!=1)return true;
 const uint8_t *b=pkt+8;size_t len=(size_t)n-8;
 switch(pkt[5]){
 case HELLO_ACK:
  if(len!=2)break;
  if(b[0]!=0){notify(cb,"Wii U plugin refused the connection.");lan_stop();return false;}
  if(i==0)pthread_mutex_lock(&input_mutex);
  p->ack=true;p->last_rx=now;
  if(i==0)pthread_mutex_unlock(&input_mutex);
  break;
 case PONG:
  if(p->ack&&(len==4||len==8)){
   p->last_rx=now;
   uint32_t received=now;
#ifdef __SWITCH__
   received=(uint32_t)(armTicksToNs(armGetSystemTick())/1000000u);
#endif
   if(i==1&&len==8&&get32(b)==p->last_ping&&stream_clock_sample(&stream_clock,get32(b),get32(b+4),received)){
    stats.clock_valid=stream_clock.valid;stats.stream_rtt_ms=stream_clock.best_rtt;
   }
  }break;
 case PING:if(p->ack&&len==4){p->last_rx=now;tx(p,PONG,b,4);}break;
 case BYE:if(p->ack&&len==1){notify(cb,"Wii U ended the session.");lan_stop();return false;}break;
 case CONFIG:
  if(i!=1||!p->ack||len!=10)break;
  {unsigned w=get16(b),h=get16(b+2),f=b[4],c=b[5],r=b[7]==1?get16(b+8):0;
   if(!w||w>1280||!h||h>720||!f||f>60||c>2||(r!=0&&r!=32000&&r!=44100&&r!=48000))break;
   p->last_rx=now;bool changed=!configured||w!=width||h!=height||c!=codec||r!=rate||f!=fps;
   width=w;height=h;fps=f;codec=c;rate=r;configured=true;
   if(changed){for(unsigned j=0;j<FRAME_SLOTS;j++)pending[j].active=false;have_delivered=false;h264_wait_idr=true;h264_reset_decoder=false;if(cb&&cb->config)cb->config(w,h,f,c,r);}}
  break;
 case VIDEO:if(i==1&&p->ack&&configured&&len>=15){
   p->last_rx=now;stats.video_datagrams++;stats.video_payload_bytes+=(uint32_t)(len-15);
   ingest_video(b,len,now,cb);}break;
 case AUDIO:case AUDIO_INDEXED:
  {bool indexed=pkt[5]==AUDIO_INDEXED;unsigned header=indexed?10:6;
   if(i==1&&p->ack&&configured&&rate&&len>=header){unsigned bytes=get16(b+header-2);if(bytes>0&&bytes<=8192&&bytes%4==0&&len==header+bytes&&(!indexed||(rate==48000&&bytes==1024&&(get32(b+4)&255u)==0))){p->last_rx=now;int16_t pcm[4096];for(unsigned k=0;k<bytes/2;k++)pcm[k]=(int16_t)get16(b+header+2*k);audio_indexed=indexed;if(indexed)audio_frame_index=get32(b+4);if(cb&&cb->audio)cb->audio(pcm,bytes,rate);audio_indexed=false;}}}
  break;
 default:break;
 }
 return true;
}
unsigned lan_update(uint32_t now,const LanInput *input,const LanCallbacks *cb){
 if(!active)return 0;
 unsigned consumed=0;
 stats.update_calls++;
 if(!clocked){clocked=true;started=now;pthread_mutex_lock(&input_mutex);last_input=now-JOY_MS;pthread_mutex_unlock(&input_mutex);for(unsigned i=0;i<2;i++){e[i].last_hello=now-RETRY_MS;e[i].last_ping=now-RETRY_MS;}}
 for(unsigned i=0;i<2;i++){
  Endpoint *p=&e[i];
  if(!p->ack&&now-p->last_hello>=RETRY_MS){uint8_t hello[18]={1,0};if(i==1)hello[1]=7;/* bit 0: Annex-B H264; bit 1: indexed audio; bit 2: clock PONG */memcpy(hello+2,"Vanilla NX2",11);tx(p,HELLO,hello,sizeof hello);p->last_hello=now;}
  if(p->ack&&now-p->last_ping>=RETRY_MS){uint8_t time[4];put32(time,now);tx(p,PING,time,4);p->last_ping=now;}
  unsigned received=0;
  while(received<RX_LIMIT&&active&&recv_one(i,now,cb))received++;
  consumed+=received;
  if(i==1){
   stats.stream_packets+=received;
   if(received==RX_LIMIT)stats.stream_limit_hits++;
  }
  if(!active)return consumed;
  if((p->ack&&now-p->last_rx>=DEAD_MS)||(!p->ack&&now-started>=10000u)){notify(cb,i==0?"Input plugin timed out / port 4404.":"Video plugin timed out / port 4406.");lan_stop();return consumed;}
 }
 if(!online&&e[0].ack&&e[1].ack){online=true;notify(cb,"Connected to Wii U. Waiting for video...");}
 input_tick(now,input,false);
 drain_h264(now,cb,false);
 for(unsigned i=0;i<FRAME_SLOTS;i++)if(pending[i].active&&now-pending[i].stamp>1000u)retire(&pending[i]);
 return consumed;
}
