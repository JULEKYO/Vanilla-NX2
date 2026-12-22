/* SPDX-License-Identifier: GPL-2.0-only
 * Local loopback test: adaptive polling cannot bypass the receive cap. */
#include "lan_client.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int listen_port(unsigned port){
 int s=socket(AF_INET,SOCK_DGRAM,0);
 assert(s>=0);
 struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
 assert(bind(s,(struct sockaddr*)&addr,sizeof addr)==0);
 return s;
}
int main(void){
 int input=listen_port(4404),stream=listen_port(4406);
 assert(lan_start(htonl(INADDR_LOOPBACK)));
 assert(lan_update(1,NULL,NULL)==0);
 struct sockaddr_in client;
 socklen_t len=sizeof client;
 unsigned char pkt[128];
 ssize_t r=recvfrom(stream,pkt,sizeof pkt,0,(struct sockaddr*)&client,&len);
 assert(r>=8&&memcmp(pkt,"WSU1",4)==0&&pkt[5]==1);
 /* Unknown type deliberately avoids configuring a codec. All consumed
  * datagrams still count toward receive fairness and adaptive sleep. */
 static const unsigned char dat[8]={'W','S','U','1',1,255,0,0};
 for(unsigned i=0;i<300;i++)assert(sendto(stream,dat,sizeof dat,0,(struct sockaddr*)&client,len)==sizeof dat);
 assert(lan_update(2,NULL,NULL)==256);
 LanStats s=lan_get_stats();
 assert(s.update_calls==2&&s.stream_packets==256&&s.stream_limit_hits==1);
 assert(lan_update(3,NULL,NULL)==44);
 s=lan_get_stats();
 assert(s.update_calls==3&&s.stream_packets==300&&s.stream_limit_hits==1);
 assert(lan_update(4,NULL,NULL)==0);
 s=lan_get_stats();
 assert(s.update_calls==4&&s.stream_packets==300&&s.stream_limit_hits==1);
 lan_stop();
 assert(lan_update(5,NULL,NULL)==0);
 close(input);close(stream);
 puts("PASS: bounded 256+44 packets, exact stats, empty and stopped receive return 0");
}
