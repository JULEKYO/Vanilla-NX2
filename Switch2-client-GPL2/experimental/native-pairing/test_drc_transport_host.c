/* SPDX-License-Identifier: GPL-2.0-only
 * Local loopback only. No live Wii U, radio, profiles, drivers or credentials. */
#include "drc_transport_host.h"
#include "../../lib/vanilla.h"
#include "../../lib/util.h"
#include "../../lib/gamepad/command.h"
#include "../../pipe/protocol/vanilla_pipe_protocol.h"
#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef VANILLA_EXPERIMENTAL_CHAIN_HOST
#include "synthetic_chain_proof.h"
#include <sys/wait.h>
#endif
typedef struct { DrcLinkReport report; atomic_bool valid;
 atomic_uint opened,released; bool wrong_socket; } Fake;
static const uint8_t selected[]={221,15,0xa4,0xc0,0xe1,0xf4,0x10,0x41,0,1,1,0x10,0x12,0,2,0,0};
static const uint8_t mac[]={2,0,1,2,3,4};
static const uint8_t symbols[]={0,1,2,3};
static void addr(struct sockaddr_in *a,unsigned port){
 *a=(struct sockaddr_in){.sin_family=AF_INET,.sin_port=htons(port),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
}
static int bound(unsigned port){
 int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);assert(fd>=0);
 struct sockaddr_in a;addr(&a,port);assert(bind(fd,(void*)&a,sizeof a)==0);
 struct timeval t={.tv_sec=3};assert(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t)==0);return fd;
}
static bool inspect(void *ctx,DrcLinkReport *r){Fake *f=ctx;*r=f->report;return atomic_load(&f->valid);}
static int endpoint(void *ctx,uint16_t local,uint16_t peer){
 Fake *f=ctx;atomic_fetch_add(&f->opened,1);
 int fd=bound(local);struct sockaddr_in a;addr(&a,f->wrong_socket?peer+1:peer);
 if(connect(fd,(void*)&a,sizeof a)<0){close(fd);return -1;}return fd;
}
static void release(void *ctx){Fake *f=ctx;atomic_fetch_add(&f->released,1);}
static const DrcHostBackend ops={inspect,endpoint,release};
#ifdef VANILLA_EXPERIMENTAL_CHAIN_HOST
static const char *auth_fixture_path;
/* Execute only the separate build-time synthetic fixture. Its seccomp guard
 * remains installed in that child; loopback sockets are used only here. */
static bool run_auth_fixture(const char *mode,uint8_t key[32]){
 int io[2];assert(pipe(io)==0);pid_t child=fork();assert(child>=0);
 if(child==0){close(io[0]);if(io[1]!=FIXTURE_PROOF_FD){if(dup2(io[1],FIXTURE_PROOF_FD)<0)_exit(126);close(io[1]);}
   execl(auth_fixture_path,auth_fixture_path,mode,(char *)NULL);_exit(127);}
 close(io[1]);uint8_t proof[FIXTURE_PROOF_SIZE+1]={0};size_t len=0;
 while(len<sizeof proof){ssize_t n=read(io[0],proof+len,sizeof proof-len);if(n<0&&errno==EINTR)continue;if(n<=0)break;len+=(size_t)n;}
 close(io[0]);int status=0;assert(waitpid(child,&status,0)==child);
 assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
 bool ok=len==FIXTURE_PROOF_SIZE&&fixture_decode(proof,mac,symbols,key);
 fixture_forget(proof,sizeof proof);if(!ok)fixture_forget(key,32);return ok;
}
#endif
static DrcPair make_ready(Fake *f,uint64_t lifetime){
 static uint64_t generation=123;
 memset(f,0,sizeof *f);atomic_init(&f->valid,true);atomic_init(&f->opened,0);atomic_init(&f->released,0);
 uint64_t now=drc_host_monotonic_ms();
 f->report=(DrcLinkReport){.local_ipv4={192,168,1,11},.peer_ipv4={192,168,1,10},.backend_auth_verified=true,
  .backend_route_bound=true,.binding_generation=++generation,.valid_until_ms=now+lifetime};
 memcpy(f->report.bssid,mac,6);
 DrcCandidate c={.frequency_mhz=5180,.beacon_ies=selected,.beacon_len=sizeof selected};
 memcpy(c.bssid,mac,6);
 DrcPair p;DrcWpsRequest q;DrcAssocRequest a;uint8_t key[32]={0};
 drc_pair_init(&p);assert(drc_pair_begin(&p,DRC_CAP_ALL,&c,true,now));
 assert(drc_pair_pin(&p,symbols,now,&q));drc_wps_forget(&q);
#ifdef VANILLA_EXPERIMENTAL_CHAIN_HOST
 assert(run_auth_fixture("--fixture-proof",key));
 /* Fresh, synthetic mock lease only AFTER validated isolated WPS/RSN child. */
 now=drc_host_monotonic_ms();f->report.valid_until_ms=now+lifetime;
#else
 memset(key,0x55,32);
#endif
 assert(drc_pair_credentials(&p,mac,key,32,true,now,&a));drc_assoc_forget(&a);
#ifdef VANILLA_EXPERIMENTAL_CHAIN_HOST
 fixture_forget(key,sizeof key);
#endif
 assert(drc_pair_link(&p,&f->report,now));return p;
}
static void send_client(int fd,unsigned port,const void *p,size_t n){
 struct sockaddr_in a;addr(&a,port);assert(sendto(fd,p,n,0,(void*)&a,sizeof a)==(ssize_t)n);
}
static uint16_t get_hid(int fd){
 uint8_t b[512];ssize_t r=recv(fd,b,sizeof b,0);assert(r>4);
 return (uint16_t)((b[2]<<8)|b[3]);
}
static void wait_release(Fake *f){
 for(unsigned i=0;i<80&&atomic_load(&f->released)==0;i++)usleep(25000);
 assert(atomic_load(&f->released)==1);vanilla_stop();
}
static void connected(void){
 vanilla_event_t e;int code=0;
 assert(vanilla_wait_event(&e)&&e.type==VANILLA_EVENT_ERROR&&e.size==sizeof code);
 memcpy(&code,e.data,sizeof code);vanilla_free_event(&e);assert(code==VANILLA_ERR_CONNECTED);
}
static void drain(int fd){uint8_t b[512];while(recv(fd,b,sizeof b,MSG_DONTWAIT)>0){}}
int main(int argc,char **argv){
#ifdef VANILLA_EXPERIMENTAL_CHAIN_HOST
 assert(argc==2);auth_fixture_path=argv[1];
 /* Reject malformed/cross-candidate/cross-selection proof before use. */
 uint8_t sample[FIXTURE_PROOF_SIZE],sample_key[32];memset(sample_key,0x55,32);
 fixture_encode(sample,mac,symbols,sample_key);assert(fixture_decode(sample,mac,symbols,sample_key));
 const unsigned corruption[]={0,8,14,18};for(unsigned k=0;k<4;k++){
   sample[corruption[k]]^=1;assert(!fixture_decode(sample,mac,symbols,sample_key));
   for(unsigned j=0;j<32;j++)assert(sample_key[j]==0);sample[corruption[k]]^=1;
 }
 fixture_forget(sample,sizeof sample);fixture_forget(sample_key,sizeof sample_key);
 /* Wrong selections and failed protection never produce a proof or acquire
  * a mock endpoint. This check precedes all loopback socket creation. */
 for(unsigned i=0;i<2;i++){
   DrcCandidate c={.frequency_mhz=5180,.beacon_ies=selected,.beacon_len=sizeof selected};memcpy(c.bssid,mac,6);
   DrcPair p;DrcWpsRequest q;uint8_t key[32]={0};Fake denied={0};atomic_init(&denied.opened,0);
   uint64_t now=drc_host_monotonic_ms();drc_pair_init(&p);assert(drc_pair_begin(&p,DRC_CAP_ALL,&c,true,now));
   uint8_t chosen[4];memcpy(chosen,symbols,4);if(!i)chosen[0]=3;
   assert(drc_pair_pin(&p,chosen,now,&q));drc_wps_forget(&q);
   assert(!run_auth_fixture(i?"--reject-rsn":"--reject-symbol",key));
   drc_pair_fail(&p);assert(drc_transport_start_host(&p,&ops,&denied)==VANILLA_ERR_INVALID_ARGUMENT);
   assert(atomic_load(&denied.opened)==0);fixture_forget(key,sizeof key);
 }
#else
 (void)argv;assert(argc==1);
#endif
 /* Control-plane socket deliberately bound to prove no Pipe CONNECT, SYNC
  * or UNBIND datagram reaches it; only the 5 existing packet endpoints. */
 int pipe=bound(VANILLA_PIPE_CMD_SERVER_PORT),vid=bound(PORT_VID-100),msg=bound(PORT_MSG-100),
 hid=bound(PORT_HID-100),aud=bound(PORT_AUD-100),cmd=bound(PORT_CMD-100);
 Fake f;DrcPair p=make_ready(&f,5000);
 /* A mismatching generation or BSSID must fail before acquiring sockets. */
 f.report.binding_generation++;
 assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_ERR_AUTH_REJECT&&atomic_load(&f.opened)==0);
 p=make_ready(&f,5000);f.report.bssid[5]++;
 assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_ERR_AUTH_REJECT&&atomic_load(&f.opened)==0);
 p=make_ready(&f,5000);drc_pair_cancel(&p);
 assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_ERR_INVALID_ARGUMENT&&atomic_load(&f.opened)==0);
 p=make_ready(&f,5000);f.report.valid_until_ms=0;
 assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_ERR_AUTH_REJECT&&atomic_load(&f.opened)==0);
 p=make_ready(&f,5000);f.wrong_socket=true;
 assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_SUCCESS);
 wait_release(&f);assert(atomic_load(&f.opened)==1); /* rejects incorrect peer port */
 p=make_ready(&f,5000);assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_SUCCESS);connected();
 assert(atomic_load(&f.opened)==5&&p.state==DRC_HANDOFF);
 assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_ERR_INVALID_ARGUMENT);
 assert(get_hid(hid)==0);vanilla_set_button(VANILLA_BTN_A,1);uint16_t held=0;
 for(unsigned i=0;i<100&&!held;i++)held=get_hid(hid);
 assert(held==0x8000);
 /* Verify the stable v0.20.1 atomic motion API feeds the same direct host
  * packet engine. All six input axes are intentionally distinct. */
 const float accel[3]={1.0f,-2.0f,3.0f};
 const float gyro[3]={0.125f,-0.25f,0.5f};
 vanilla_set_motion(accel,gyro);
 const uint8_t expected_accel[]={0x60,0x09,0xe0,0xfc,0x40,0x06};
 bool got_motion=false;
 for(unsigned i=0;i<100&&!got_motion;i++){
   uint8_t motion[128];assert(recv(hid,motion,sizeof motion,0)==sizeof motion);
   /* Exact signed LE accel Z/X/Y, positive roll/pitch and negative yaw.
    * Gyro encoding scales rad/s to the existing signed 24-bit values. */
   int32_t values[3];
   for(unsigned k=0;k<3;k++){
      uint8_t *q=motion+21+3*k;
      uint32_t v=q[0]|((uint32_t)q[1]<<8)|((uint32_t)q[2]<<16);
      values[k]=(int32_t)((v&0x800000)?(v|0xff000000):v);
   }
   if(!memcmp(motion+15,expected_accel,sizeof expected_accel)&&
      values[0]>=3675&&values[0]<=3677&&values[1]>=918&&values[1]<=920&&
      values[2]>=-1839&&values[2]<=-1837)got_motion=true;
 }
 assert(got_motion);
 /* Actual existing AudioPacket parser, one synthetic 4-byte PCM frame. */
 uint8_t pcm[8+512]={0};pcm[2]=2; /* 128 signed stereo frames */
 for(unsigned i=8;i<sizeof pcm;i++)pcm[i]=(uint8_t)(i*17u);
 send_client(aud,PORT_AUD,pcm,sizeof pcm);
 /* Actual Command parser sends ACK for an unknown benign query. */
 CmdHeader request={.packet_type=PACKET_TYPE_REQUEST,.query_type=0xffff,.seq_id=73};
 send_client(cmd,PORT_CMD,&request,sizeof request);
 CmdHeader answer;assert(recv(cmd,&answer,sizeof answer,0)==sizeof answer);
 assert(answer.packet_type==PACKET_TYPE_REQUEST_ACK&&answer.query_type==0xffff&&answer.seq_id==73);
 /* Synthetic one-fragment Wii U-style IDR envelope, not decodable picture.
  * Tests actual video packet assembly/event delivery only. */
 uint8_t video[20]={0};
 uint16_t w0=(uint16_t)(reverse_bits(1,10)<<6),w1=(uint16_t)(2|8|(reverse_bits(4,11)<<5));
 video[0]=(uint8_t)reverse_bits(w0&255,8);video[1]=(uint8_t)reverse_bits(w0>>8,8);
 video[2]=(uint8_t)reverse_bits(w1&255,8);video[3]=(uint8_t)reverse_bits(w1>>8,8);
 video[8]=0x80;video[16]=0x11;video[17]=0x22;video[18]=0x33;video[19]=0x44;
 send_client(vid,PORT_VID,video,sizeof video);
 bool got_audio=false,got_video=false;vanilla_event_t e;
 for(unsigned i=0;i<12&&!(got_audio&&got_video);i++){
  assert(vanilla_wait_event(&e));
  if(e.type==VANILLA_EVENT_AUDIO){assert(e.size==sizeof pcm-8&&!memcmp(e.data,pcm+8,sizeof pcm-8));got_audio=true;}
  if(e.type==VANILLA_EVENT_VIDEO){
    uint8_t expected[512];size_t prefix=vanilla_generate_h264_header(expected,sizeof expected);
    const uint8_t slice_and_payload[]={0,0,0,1,0x25,0xb8,4,0xff,0x11,0x22,0x33,0x44};
    assert(prefix+sizeof slice_and_payload<=sizeof expected);
    memcpy(expected+prefix,slice_and_payload,sizeof slice_and_payload);
    assert(e.size==prefix+sizeof slice_and_payload&&!memcmp(e.data,expected,e.size));got_video=true;
  }
  vanilla_free_event(&e);
 }
 assert(got_audio&&got_video);
 vanilla_stop();assert(atomic_load(&f.released)==1);
 uint8_t b[512];ssize_t n;uint16_t last=0xffff;
 while((n=recv(hid,b,sizeof b,MSG_DONTWAIT))>0){assert(n>4);last=(uint16_t)((b[2]<<8)|b[3]);}
 assert(last==0);for(unsigned i=15;i<30;i++)assert(b[i]==0);
 /* Reconnect and verify expiry/loss shuts the worker and releases once. */
 p=make_ready(&f,5000);assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_SUCCESS);connected();
 atomic_store(&f.valid,false);wait_release(&f);drain(hid);
 p=make_ready(&f,500);assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_SUCCESS);connected();
 wait_release(&f);drain(hid);
 p=make_ready(&f,5000);assert(drc_transport_start_host(&p,&ops,&f)==VANILLA_SUCCESS);
 vanilla_stop();assert(atomic_load(&f.released)==1);drain(hid);
 assert(recv(pipe,b,sizeof b,MSG_DONTWAIT)<0&&(errno==EAGAIN||errno==EWOULDBLOCK));
 close(pipe);close(vid);close(msg);close(hid);close(aud);close(cmd);
 puts("PASS: verified one-shot host lease, exact connected UDP five-port mapping, existing HID/six-axis/PCM/command/video-event pipeline, neutral stop, reconnect, wrong route/port/expiry/loss, no Pipe handshake");
#ifdef VANILLA_EXPERIMENTAL_CHAIN_HOST
 puts("PASS: synthetic symbols -> actual isolated WPS/RSN -> fresh MOCK lease -> GamePad packet pipeline; wrong symbol/RSN opened no endpoints; no real radio");
#endif
}
