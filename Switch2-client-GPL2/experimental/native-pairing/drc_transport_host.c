/* SPDX-License-Identifier: GPL-2.0-only */
#include "drc_transport_host.h"
#include <arpa/inet.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "../../lib/vanilla.h"
#include "../../lib/util.h"
#include "../../lib/gamepad/gamepad.h"
#include "../../lib/gamepad/input.h"
#include "../../lib/gamepad/audio.h"
#include "../../lib/gamepad/video.h"
#include "../../lib/gamepad/command.h"
#include "../../pipe/protocol/vanilla_pipe_protocol.h"
/* Existing serialized event-loop lifecycle, private to this experimental build. */
extern int vanilla_start_internal(uint32_t,vanilla_bssid_t,vanilla_psk_t,thread_start_t,void*);
extern void gamepad_direct_host_mode(int enabled);
typedef struct {
 DrcHostBackend ops;void *ctx;DrcLinkReport initial;
} HostLease;
uint64_t drc_host_monotonic_ms(void){
 struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t)!=0)return UINT64_MAX;
 return (uint64_t)t.tv_sec*1000u+(uint64_t)t.tv_nsec/1000000u;
}
static bool live(HostLease *l){
 DrcLinkReport now={0};
 return l->ops.inspect(l->ctx,&now)&&now.backend_auth_verified&&now.backend_route_bound&&
  now.binding_generation==l->initial.binding_generation&&now.valid_until_ms>drc_host_monotonic_ms()&&
  !memcmp(now.bssid,l->initial.bssid,6)&&!memcmp(now.local_ipv4,l->initial.local_ipv4,4)&&
  !memcmp(now.peer_ipv4,l->initial.peer_ipv4,4);
}
/* Physical DRC address isn't routed in this test. Require connected IPv4
 * datagram endpoints on literal 127.0.0.1, with exact upstream port pairs. */
static bool verify_fd(int fd,uint16_t local,uint16_t peer){
 int type=0;socklen_t n=sizeof type;
 struct sockaddr_in l={0},r={0};socklen_t a=sizeof l,b=sizeof r;
 if(fd<0||getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&n)<0||type!=SOCK_DGRAM||
    getsockname(fd,(struct sockaddr*)&l,&a)<0||getpeername(fd,(struct sockaddr*)&r,&b)<0||
    a!=sizeof l||b!=sizeof r||l.sin_family!=AF_INET||r.sin_family!=AF_INET||
    l.sin_addr.s_addr!=htonl(INADDR_LOOPBACK)||r.sin_addr.s_addr!=htonl(INADDR_LOOPBACK)||
    ntohs(l.sin_port)!=local||ntohs(r.sin_port)!=peer)return false;
 struct timeval timeout={.tv_usec=250000};
 return setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout)==0;
}
static void release_lease(HostLease *l){l->ops.release(l->ctx);free(l);}
void drc_host_gamepad_worker(thread_data_t *data){
 HostLease *lease=data->thread_data;
 gamepad_context_t info={.event_loop=data->event_loop,.socket_vid=-1,.socket_msg=-1,
  .socket_hid=-1,.socket_aud=-1,.socket_cmd=-1};
 int *fds[]={&info.socket_vid,&info.socket_msg,&info.socket_hid,&info.socket_aud,&info.socket_cmd};
 uint16_t ports[]={PORT_VID,PORT_MSG,PORT_HID,PORT_AUD,PORT_CMD};
 pthread_t threads[4];unsigned running=0;bool enabled=false;
 void *(*const listeners[])(void*)={listen_video,listen_audio,listen_input,listen_command};
 if(!live(lease))goto done;
 for(unsigned i=0;i<5;i++){
  if(is_interrupted()||!live(lease))goto done;
  int fd=lease->ops.take_endpoint(lease->ctx,ports[i],ports[i]-100);
  if(fd<0)goto done;
  bool duplicate=false;for(unsigned j=0;j<i;j++)if(*fds[j]==fd)duplicate=true;
  if(duplicate)goto done; /* prior slot owns descriptor, don't double-close */
  *fds[i]=fd;
  if(!verify_fd(fd,ports[i],ports[i]-100))goto done;
 }
 if(is_interrupted()||!live(lease))goto done;
 gamepad_direct_host_mode(1);enabled=true;
 for(;running<4;running++)if(pthread_create(&threads[running],NULL,listeners[running],&info))break;
 if(running!=4||is_interrupted()||!live(lease))goto done;
 /* This is a local mock connected event, not a radio association. */
 int connected=VANILLA_ERR_CONNECTED;push_event(info.event_loop,VANILLA_EVENT_ERROR,&connected,sizeof connected);
 while(!is_interrupted()&&live(lease))usleep(25000);
done:
 /* Stop all listeners before closing descriptors or dropping the lease.
  * Existing input thread attempts its best-effort neutral release. */
 force_interrupt();
 for(unsigned i=0;i<running;i++)pthread_join(threads[i],NULL);
 if(enabled)gamepad_direct_host_mode(0);
 for(unsigned i=0;i<5;i++)if(*fds[i]>=0)close(*fds[i]);
 release_lease(lease);
}
int drc_transport_start_host(DrcPair *pair,const DrcHostBackend *backend,void *ctx){
 if(!pair||pair->state!=DRC_LINK_READY||!backend||!backend->inspect||
    !backend->take_endpoint||!backend->release)return VANILLA_ERR_INVALID_ARGUMENT;
 DrcLinkReport report={0};
 if(!backend->inspect(ctx,&report)||!drc_pair_take_link(pair,&report,drc_host_monotonic_ms())){
  drc_pair_fail(pair);return VANILLA_ERR_AUTH_REJECT;
 }
 HostLease *lease=calloc(1,sizeof *lease);
 if(!lease){backend->release(ctx);return VANILLA_ERR_OUT_OF_MEMORY;}
 lease->ops=*backend;lease->ctx=ctx;lease->initial=report;
 vanilla_bssid_t bssid={0};vanilla_psk_t psk={0};
 int rc=vanilla_start_internal(0,bssid,psk,drc_host_gamepad_worker,lease);
 if(rc!=VANILLA_SUCCESS)release_lease(lease);
 return rc;
}
