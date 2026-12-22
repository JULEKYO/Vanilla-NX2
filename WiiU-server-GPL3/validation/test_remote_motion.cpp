// SPDX-License-Identifier: GPL-3.0-or-later
#include "../wiiu/input-plugin/src/remote_motion.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace wsu;
static bool close(float a,float b){return std::fabs(a-b)<0.00001f;}
int main(){
 uint8_t bytes[22]={0,1,1,2,3,4,5,6,7,8,0xf8,0x00,0x04,0x00,0xfe,0x0c,0xf9,0xc0,0x0c,0x80,0xed,0x40};
 MotionWire w; assert(parseMotion(bytes,sizeof bytes,w));assert(w.timeUs==0x0102030405060708ull&&w.accel[0]==-2048&&w.accel[1]==1024&&w.accel[2]==-500&&w.gyro[0]==-1600&&w.gyro[1]==3200&&w.gyro[2]==-4800);
 auto m=convertMotion(w);assert(close(m.accel[0],1)&&close(m.accel[1],.5f)&&close(m.accel[2],500.f/2048));assert(close(m.gyro[0],1600.f/5760)&&close(m.gyro[1],-3200.f/5760)&&close(m.gyro[2],-4800.f/5760));
 assert(!parseMotion(bytes,21,w));bytes[0]=1;assert(!parseMotion(bytes,22,w));bytes[0]=0;bytes[1]=2;assert(!parseMotion(bytes,22,w));bytes[1]=1;assert(parseMotion(bytes,22,w));
 RemoteMotion state;assert(state.update(w,65534,1000));assert(state.get(1000,m));assert(!state.update(w,65535,1100));assert(!state.get(1150,m)); // repeats cannot prolong freshness
 w.timeUs+=200000;assert(state.update(w,0,1200));assert(state.get(1200,m)&&close(m.relativeAngle[0],0));
 w.timeUs+=50000;assert(state.update(w,2,1250));assert(state.get(1250,m)&&close(m.relativeAngle[0],.05f*1600.f/5760));assert(!state.update(w,1,1251)); // wrap/reorder
 MotionWire invalid{};assert(!state.update(invalid,1,1252));assert(state.get(1252,m));assert(state.update(invalid,3,1253));assert(!state.get(1253,m));
 w.timeUs+=4000;assert(state.update(w,4,1254));assert(state.get(1254,m)&&close(m.relativeAngle[0],0));state.reset();assert(!state.get(1254,m));
 assert(state.update(w,22,0xfffffff0u));assert(state.get(0x20,m));assert(!state.get(0x90,m));
 puts("PASS: BE kind13, signed axes/units, invalid and stale release, duplicate/reorder and sequence/time wrap, bounded relative angle");
}
