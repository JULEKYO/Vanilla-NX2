// SPDX-License-Identifier: GPL-2.0-only
// Host integration test: exercise the upstream client's ordinary UDP API
// against a loopback bridge; no Wii U, real credentials or console needed.
#include <arpa/inet.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "vanilla.h"
#include "../pipe/protocol/vanilla_pipe_protocol.h"
static int fd;
static void *fake(void *unused) {
 (void)unused;
 struct sockaddr_in from;socklen_t size=sizeof from;
 vanilla_pipe_command_t c;
 assert(recvfrom(fd,&c,sizeof c,0,(void*)&from,&size)==4);
 assert(c.control_code==VANILLA_PIPE_CC_SYNC && ntohs(c.sync.code)==123 && c.sync.region==VANILLA_REGION_EUROPE);
 const unsigned char ack=VANILLA_PIPE_CC_BIND_ACK;
 assert(sendto(fd,&ack,1,0,(void*)&from,size)==1);
 memset(&c,0,sizeof c);c.control_code=VANILLA_PIPE_CC_SYNC_SUCCESS;
 c.connection.bssid.bssid[0]=42;
 assert(sendto(fd,&c,sizeof c,0,(void*)&from,size)==sizeof c);
 return NULL;
}
int main(void){
 fd=socket(AF_INET,SOCK_DGRAM,0);assert(fd>=0);
 struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(VANILLA_PIPE_CMD_SERVER_PORT),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
 assert(bind(fd,(void*)&addr,sizeof addr)==0);
 for(int i=0;i<5;i++){
   pthread_t server;assert(!pthread_create(&server,NULL,fake,NULL));
   vanilla_set_region(VANILLA_REGION_EUROPE);
   assert(vanilla_sync(123,addr.sin_addr.s_addr)==VANILLA_SUCCESS);
   assert(vanilla_sync(123,addr.sin_addr.s_addr)==VANILLA_ERR_BUSY);
   vanilla_event_t e;assert(vanilla_wait_event(&e)&&e.type==VANILLA_EVENT_SYNC&&e.size==sizeof(vanilla_sync_event_t));
   vanilla_sync_event_t result;memcpy(&result,e.data,sizeof result);vanilla_free_event(&e);
   assert(result.status==VANILLA_SUCCESS&&result.data.bssid.bssid[0]==42);
   vanilla_stop();assert(!pthread_join(server,NULL));
 }
 close(fd);
 puts("OK: five bridge pairing/stop/restart cycles; concurrent start rejected.");
}
