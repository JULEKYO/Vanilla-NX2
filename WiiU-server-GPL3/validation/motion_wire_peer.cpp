// SPDX-License-Identifier: GPL-3.0-or-later
// Separate GPL3 host fixture for exact GPL2 client executable over localhost UDP.
#include "../protocol/wsu_protocol.h"
#include "../wiiu/input-plugin/src/remote_motion.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <poll.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
using namespace wsu;
static int sock(int port){int s=socket(AF_INET,SOCK_DGRAM,0);assert(s>=0);sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);assert(bind(s,(sockaddr*)&a,sizeof a)==0);return s;}
static uint32_t ms(){return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
int main(){pollfd sockets[]={{sock(4404),POLLIN,0},{sock(4406),POLLIN,0}};uint16_t seq=0;uint32_t start=ms();unsigned legacy=0,gyro=0,valid=0,invalid=0,bye=0;RemoteMotion state;bool ack[2]={};
 while(ms()-start<5000&&bye<2){assert(poll(sockets,2,100)>=0);for(int i=0;i<2;i++)if(sockets[i].revents&POLLIN){uint8_t data[2048],out[2048];sockaddr_in peer{};socklen_t npeer=sizeof peer;int n=recvfrom(sockets[i].fd,data,sizeof data,0,(sockaddr*)&peer,&npeer);WsuHeader h{};assert(n>=8&&wsu_parse_header(data,n,&h)>=0);const uint8_t*b=data+8;size_t len=n-8;int send=0;
 if(h.type==WSU_PKT_HELLO){WsuHello p;assert(wsu_parse_hello(b,len,&p)>0&&p.role==WSU_ROLE_HOST);WsuHelloAck a{};a.status=WSU_HELLO_OK;a.slot=WSU_NO_SLOT;send=wsu_pack_hello_ack(out,sizeof out,seq++,&a);ack[i]=true;}
 else if(h.type==WSU_PKT_PING){uint32_t t;assert(wsu_parse_timestamp(b,len,&t)==4);send=wsu_pack_pong(out,sizeof out,seq++,t);}
 else if(h.type==WSU_PKT_INPUT_BUNDLE){assert(i==0&&ack[0]);WsuInputState p[WSU_MAX_PLAYERS];uint32_t t;uint8_t count;assert(wsu_parse_input_bundle(b,len,&t,p,&count)==31&&count==1&&p[0].slot==0);if(p[0].flags&WSU_INPUT_FLAG_GYRO){assert(p[0].gyroPitch==-1600&&p[0].gyroYaw==3200&&p[0].gyroRoll==-4800&&p[0].touchX==100&&p[0].touchY==200);gyro++;}else legacy++;}
 else if(h.type==kMotionPacketType){assert(i==0&&ack[0]);MotionWire w;assert(parseMotion(b,len,w));state.update(w,h.seq,ms());MotionSample m;if(w.valid){assert(w.timeUs==0x0102030405060708ull&&w.accel[0]==-2048&&w.accel[1]==1024&&w.accel[2]==-500);assert(state.get(ms(),m)&&m.accel[0]==1.f);valid++;}else{assert(!state.get(ms(),m));invalid++;}}
 else if(h.type==WSU_PKT_BYE){bye++;}
 if(send>0)assert(sendto(sockets[i].fd,out,send,0,(sockaddr*)&peer,npeer)==send);
 }}
 for(auto&s:sockets){close(s.fd);}
 assert(legacy&&gyro&&valid&&invalid&&bye==2);printf("PASS: exact v0.20 client → actual GPL3 kind13 parser/unit conversion over UDP; legacy=%u gyro=%u valid=%u invalid=%u BYE=%u\n",legacy,gyro,valid,invalid,bye);
}
