/* SPDX-License-Identifier: GPL-2.0-only
 * Synthetic fixtures only. No actual BSSID, PIN, credential or radio. */
#include "drc_pairing.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const uint8_t selected[]={221,15,0xa4,0xc0,0xe1,0xf4,0x10,0x41,0,1,1,0x10,0x12,0,2,0,0};
static const uint8_t fragments[]={221,7,0xa4,0xc0,0xe1,0xf4,0x10,0x41,0,221,12,0xa4,0xc0,0xe1,0xf4,1,1,0x10,0x12,0,2,0,0};
static const uint8_t foreign[]={221,15,0,0x50,0xf2,4,0x10,0x41,0,1,1,0x10,0x12,0,2,0,0};
static const uint8_t pbc[]={221,15,0xa4,0xc0,0xe1,0xf4,0x10,0x41,0,1,1,0x10,0x12,0,2,0,4};
static const uint8_t unselected[]={221,9,0xa4,0xc0,0xe1,0xf4,0x10,0x41,0,1,0};
static const uint8_t only_selected[]={221,9,0xa4,0xc0,0xe1,0xf4,0x10,0x41,0,1,1};
static const uint8_t duplicate[]={221,14,0xa4,0xc0,0xe1,0xf4,0x10,0x41,0,1,1,0x10,0x41,0,1,0};
static const uint8_t synthetic_mac[]={2,0,1,2,3,4};
static const uint8_t symbols[]={1,0,2,3};
static bool zeroed(const void *p,size_t n){const uint8_t *b=p;for(size_t i=0;i<n;i++)if(b[i])return false;return true;}
static DrcCandidate candidate(void){
 DrcCandidate c={.frequency_mhz=5180,.beacon_ies=selected,.beacon_len=sizeof selected};
 memcpy(c.bssid,synthetic_mac,6);return c;
}
static DrcPair to_credential(void){
 DrcPair s;DrcCandidate c=candidate();DrcWpsRequest req;
 drc_pair_init(&s);assert(drc_pair_begin(&s,DRC_CAP_ALL,&c,true,100));
 assert(drc_pair_pin(&s,symbols,110,&req));assert(s.state==DRC_WAIT_CREDENTIAL);
 assert(memcmp(req.bssid,synthetic_mac,6)==0&&strcmp(req.pin,"10235678")==0);
 drc_wps_forget(&req);assert(zeroed(&req,sizeof req));
 assert(!drc_pair_pin(&s,symbols,111,&req)&&zeroed(&req,sizeof req));return s;
}
static void ie_tests(void){
 assert(drc_pairing_ie(selected,sizeof selected));assert(drc_pairing_ie(fragments,sizeof fragments));
 assert(drc_pairing_ie(only_selected,sizeof only_selected));
 assert(!drc_pairing_ie(foreign,sizeof foreign));assert(!drc_pairing_ie(pbc,sizeof pbc));
 assert(!drc_pairing_ie(unselected,sizeof unselected));assert(!drc_pairing_ie(duplicate,sizeof duplicate));
 for(size_t n=0;n<sizeof selected;n++)assert(!drc_pairing_ie(selected,n));
 assert(!drc_pairing_ie(selected,sizeof selected-1));assert(!drc_pairing_ie(NULL,10));
 DrcCandidate c=candidate();assert(drc_candidate(&c));
 c.frequency_mhz=2412;assert(!drc_candidate(&c));c.frequency_mhz=5180;c.bssid[0]=1;assert(!drc_candidate(&c));
 c=candidate();c.beacon_ies=foreign;c.beacon_len=sizeof foreign;c.probe_ies=selected;c.probe_len=sizeof selected;
 assert(drc_candidate(&c));
 uint8_t bytes[256];uint32_t x=1;
 for(unsigned i=0;i<20000;i++){
  size_t len=i%sizeof bytes;
  for(size_t j=0;j<len;j++){x=x*1664525u+1013904223u;bytes[j]=(uint8_t)(x>>24);}
  (void)drc_pairing_ie(bytes,len);
 }
}
static void state_tests(void){
 DrcCandidate c=candidate();DrcPair s;DrcWpsRequest q;
 drc_pair_init(&s);assert(!drc_pair_begin(&s,DRC_CAP_ALL,&c,false,1)&&s.state==DRC_IDLE);
 assert(!drc_pair_begin(&s,0,&c,true,1)&&s.state==DRC_BLOCKED&&s.missing_capabilities==DRC_CAP_ALL);
 assert(!drc_pair_pin(&s,symbols,2,&q)&&zeroed(&q,sizeof q));
 assert(!drc_pair_begin(&s,DRC_CAP_ALL,&c,true,2));
 drc_pair_init(&s);assert(drc_pair_begin(&s,DRC_CAP_ALL,&c,true,10));
 const uint8_t invalid[]={4,0,0,0};assert(!drc_pair_pin(&s,invalid,11,&q));
 assert(s.state==DRC_WAIT_PIN&&zeroed(&q,sizeof q));drc_pair_cancel(&s);
 assert(s.state==DRC_CANCELLED&&zeroed(s.bssid,6));
 drc_pair_init(&s);assert(drc_pair_begin(&s,DRC_CAP_ALL,&c,true,100));
 assert(!drc_pair_pin(&s,symbols,60100,&q)&&s.state==DRC_TIMEOUT);
 DrcAssocRequest r;uint8_t key[32];memset(key,0x55,sizeof key);
 s=to_credential();uint8_t other[6]={2,1,1,2,3,4};
 assert(!drc_pair_credentials(&s,other,key,sizeof key,true,120,&r)&&s.state==DRC_FAILED&&zeroed(&r,sizeof r));
 s=to_credential();assert(!drc_pair_credentials(&s,synthetic_mac,key,31,true,120,&r)&&zeroed(&r,sizeof r));
 s=to_credential();assert(!drc_pair_credentials(&s,synthetic_mac,key,32,false,120,&r)&&s.state==DRC_FAILED&&zeroed(&r,sizeof r));
 s=to_credential();assert(drc_pair_credentials(&s,synthetic_mac,key,sizeof key,true,120,&r));
 assert(strcmp(r.ssid,"WiiU020001020304")==0&&r.require_drc_protection&&memcmp(r.psk,key,32)==0);
 drc_assoc_forget(&r);assert(zeroed(&r,sizeof r));
 DrcLinkReport link={.local_ipv4={192,168,1,11},.peer_ipv4={192,168,1,10},.binding_generation=1,.valid_until_ms=10000};
 memcpy(link.bssid,synthetic_mac,6);
 assert(!drc_pair_link(&s,&link,130)&&s.state==DRC_FAILED);
 s=to_credential();assert(drc_pair_credentials(&s,synthetic_mac,key,32,true,120,&r));drc_assoc_forget(&r);
 link.backend_auth_verified=true;link.backend_route_bound=true;
 assert(drc_pair_link(&s,&link,130)&&s.state==DRC_LINK_READY);
 assert(zeroed(s.bssid,6));drc_pair_cancel(&s);assert(s.state==DRC_CANCELLED);
 s=to_credential();assert(drc_pair_credentials(&s,synthetic_mac,key,32,true,120,&r));drc_assoc_forget(&r);
 assert(drc_pair_link(&s,&link,130));assert(drc_pair_take_link(&s,&link,131));
 assert(s.state==DRC_HANDOFF&&!drc_pair_take_link(&s,&link,132)&&!s.link_generation);
 s=to_credential();assert(drc_pair_credentials(&s,synthetic_mac,key,32,true,120,&r));drc_assoc_forget(&r);
 assert(drc_pair_link(&s,&link,130));assert(!drc_pair_take_link(&s,&link,5130)&&s.state==DRC_TIMEOUT);
 s=to_credential();assert(!drc_pair_credentials(&s,synthetic_mac,key,32,true,60110,&r)&&s.state==DRC_TIMEOUT);
 s=to_credential();assert(drc_pair_credentials(&s,synthetic_mac,key,32,true,120,&r));drc_assoc_forget(&r);
 link.peer_ipv4[3]=12;assert(!drc_pair_link(&s,&link,130)&&s.state==DRC_FAILED);
}
int main(void){ie_tests();state_tests();puts("PASS: typed 5 GHz DRC IE parser, 20k malformed inputs, explicit capability/PIN/credential/link gate, cancel/timeout/secret-wipe");}
