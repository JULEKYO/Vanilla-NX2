// SPDX-License-Identifier: GPL-2.0-only
#include "switch.h"
#include "direct_probe.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
enum {OK,DISABLED,INITFAIL,CREATEFAIL,SUBMITFAIL,PROCESSFAIL,TIMEOUT,RESULTFAIL,DATAFAIL};
static int mode, refs, requests, calls, polls;
static uint64_t ticks;
static Service general={1};
Result nifmInitialize(int t){assert(t==0);if(mode==INITFAIL)return 0x11;refs++; return 0;}
void nifmExit(void){assert(refs>0);refs--;}
Result nifmIsWirelessCommunicationEnabled(bool *o){*o=mode!=DISABLED;return 0;}
Result nifmGetInternetConnectionStatus(NifmInternetConnectionType*t,uint32_t*s,NifmInternetConnectionStatus*z){*t=2;*s=0;*z=3;return 0;}
Result nifmGetCurrentIpAddress(uint32_t *p){memcpy(p,(uint8_t[]){192,168,7,2},4);return 0;}
Service *nifmGetServiceSession_GeneralService(void){return &general;}
void serviceAssumeDomain(Service *s){assert(s->valid);}
void serviceClose(Service*s){if(s->valid){assert(requests==1);requests--;s->valid=0;}}
uint64_t armGetSystemTick(void){return ticks;}
uint64_t armTicksToNs(uint64_t t){return t;}
void svcSleepThread(int64_t t){ticks+=t;}
Result mock_dispatch(Service*s,int cmd,void*out,size_t sz,MockDispatchParams arg){
  calls++;assert(refs>0&&s->valid);
  if(s==&general){
    if(cmd==2){if(mode==CREATEFAIL)return 0x22; assert(arg.out_num_objects==1&&arg.out_objects);arg.out_objects->valid=1;requests++;return 0;}
    assert(cmd==11);if(mode==DATAFAIL)return 0x99;
    assert(sz==sizeof(uint32_t)&&arg.buffers[0].size==DIRECT_PROBE_AP_RECORD_SIZE*DIRECT_PROBE_MAX_AP_RECORDS);
    *(uint32_t*)out=2;
    memcpy(arg.buffers[0].data,"WiiU123456abcdef",16);
    return 0;
  }
  assert(requests==1);
  switch(cmd){
    case 0: return mode==SUBMITFAIL?0x33:0;
    case 1: assert(sz==1);if(mode==PROCESSFAIL)return 0x44;*(uint8_t*)out=(mode==TIMEOUT||polls++<3);return 0;
    case 2: return mode==RESULTFAIL?0x66:0;
    default:assert(0);return -1;
  }
}
int main(void){
  for(mode=OK;mode<=DATAFAIL;mode++){
    DirectProbe p;refs=requests=calls=polls=ticks=0;
    direct_probe(&p);assert(!refs&&!requests&&!calls); /* no scan from status */
    direct_probe_scan(&p);
    assert(p.scan_attempted&&!refs&&!requests);
    if(mode==OK){assert(p.scan_known&&p.scan_candidates==1&&!p.scan_result&&ticks==150000000ULL);}
    else if(mode==TIMEOUT){assert(p.scan_timed_out&&!p.scan_known&&ticks==6000000000ULL);}
    else {assert(!p.scan_known&&!p.scan_timed_out);}
    if(mode==DISABLED||mode==INITFAIL)assert(!calls);
  }
  puts("PASS: mock IPC lifecycle, status no-scan, scan success/error/timeout cleanup");
}
