/* SPDX-License-Identifier: GPL-2.0-only */
#include "drc_pairing.h"
#include <string.h>
#define IE_LIMIT 4096u
#define WPS_LIMIT 2048u
#define PIN_TIMEOUT_MS 60000u
#define CRED_TIMEOUT_MS 60000u
#define LINK_TIMEOUT_MS 15000u
#define HANDOFF_TIMEOUT_MS 5000u
static void wipe(void *ptr,size_t n){volatile unsigned char *p=ptr;while(n--)*p++=0;}
static bool nonzero(const uint8_t *p,size_t n){uint8_t bits=0;for(size_t i=0;i<n;i++)bits|=p[i];return bits!=0;}
static bool bssid_valid(const uint8_t *p){return p&&nonzero(p,6)&&!(p[0]&1);}
static bool equal_mac(const uint8_t *a,const uint8_t *b){return a&&b&&memcmp(a,b,6)==0;}
static uint16_t get16(const uint8_t *b){return (uint16_t)(((uint16_t)b[0]<<8)|b[1]);}
/* Independent bounded extraction of Vanilla's documented proprietary vendor
 * IE, requiring Selected Registrar and rejecting PBC. No SSID-only matching. */
bool drc_pairing_ie(const uint8_t *ies,size_t len){
 static const uint8_t oui[]={0xa4,0xc0,0xe1,0xf4};
 uint8_t wps[WPS_LIMIT];size_t used=0,pos=0;
 if(!ies||!len||len>IE_LIMIT)return false;
 while(pos<len){
  if(len-pos<2)return false;
  unsigned type=ies[pos],count=ies[pos+1];pos+=2;
  if(count>len-pos)return false;
  if(type==221&&count>=sizeof oui&&memcmp(ies+pos,oui,sizeof oui)==0){
   size_t payload=count-sizeof oui;
   if(payload>sizeof wps-used)return false;
   memcpy(wps+used,ies+pos+sizeof oui,payload);used+=payload;
  }
  pos+=count;
 }
 bool selected_seen=false,password_seen=false,selected=false;
 uint16_t password=0;
 for(pos=0;pos<used;){
  if(used-pos<4)return false;
  unsigned attr=get16(wps+pos),count=get16(wps+pos+2);pos+=4;
  if(count>used-pos)return false;
  if(attr==0x1041){
   if(selected_seen||count!=1||wps[pos]>1)return false;
   selected_seen=true;selected=wps[pos]!=0;
  }else if(attr==0x1012){
   if(password_seen||count!=2)return false;
   password_seen=true;password=get16(wps+pos);
  }
  pos+=count;
 }
 /* hostap permits omitted password ID but rejects explicit 0x0004 PBC.
  * Fail closed on ambiguous duplicates and malformed lengths. */
 return selected_seen&&selected&&(!password_seen||password!=4);
}
bool drc_candidate(const DrcCandidate *c){
 return c&&bssid_valid(c->bssid)&&c->frequency_mhz>=4900&&c->frequency_mhz<5925&&
  (drc_pairing_ie(c->beacon_ies,c->beacon_len)||drc_pairing_ie(c->probe_ies,c->probe_len));
}
void drc_pair_init(DrcPair *p){if(p){memset(p,0,sizeof *p);p->state=DRC_IDLE;}}
static uint64_t deadline(uint64_t ms,uint64_t length){return ms>UINT64_MAX-length?UINT64_MAX:ms+length;}
static bool pending(DrcState s){return s==DRC_WAIT_PIN||s==DRC_WAIT_CREDENTIAL||s==DRC_WAIT_LINK||s==DRC_LINK_READY;}
static void finish(DrcPair *p,DrcState s){if(p){wipe(p->bssid,sizeof p->bssid);wipe(p->link_bssid,6);wipe(p->link_local,4);wipe(p->link_peer,4);p->link_generation=0;p->deadline_ms=0;p->state=s;}}
void drc_pair_poll(DrcPair *p,uint64_t now_ms){if(p&&pending(p->state)&&now_ms>=p->deadline_ms)finish(p,DRC_TIMEOUT);}
void drc_pair_cancel(DrcPair *p){if(p&&(pending(p->state)||p->state==DRC_LINK_READY))finish(p,DRC_CANCELLED);}
void drc_pair_fail(DrcPair *p){if(p&&(pending(p->state)||p->state==DRC_LINK_READY))finish(p,DRC_FAILED);}
void drc_wps_forget(DrcWpsRequest *r){if(r)wipe(r,sizeof *r);}
void drc_assoc_forget(DrcAssocRequest *r){if(r)wipe(r,sizeof *r);}
bool drc_pair_begin(DrcPair *p,unsigned caps,const DrcCandidate *c,bool confirmed,uint64_t now_ms){
 if(!p||p->state!=DRC_IDLE||!confirmed)return false;
 p->missing_capabilities=DRC_CAP_ALL&~caps;
 if(p->missing_capabilities){finish(p,DRC_BLOCKED);return false;}
 if(!drc_candidate(c)){finish(p,DRC_FAILED);return false;}
 memcpy(p->bssid,c->bssid,6);p->state=DRC_WAIT_PIN;
 p->deadline_ms=deadline(now_ms,PIN_TIMEOUT_MS);return true;
}
bool drc_pair_pin(DrcPair *p,const uint8_t symbols[4],uint64_t now_ms,DrcWpsRequest *out){
 drc_wps_forget(out);drc_pair_poll(p,now_ms);
 if(!p||p->state!=DRC_WAIT_PIN||!out||!symbols)return false;
 for(unsigned i=0;i<4;i++)if(symbols[i]>3)return false;
 memcpy(out->bssid,p->bssid,6);
 /* Match upstream user-entered symbol PIN format; do not invent, derive
  * from a BSSID or try another PIN automatically. */
 for(unsigned i=0;i<4;i++)out->pin[i]=(char)('0'+symbols[i]);
 memcpy(out->pin+4,"5678",5);
 p->state=DRC_WAIT_CREDENTIAL;p->deadline_ms=deadline(now_ms,CRED_TIMEOUT_MS);return true;
}
bool drc_pair_credentials(DrcPair *p,const uint8_t bssid[6],const uint8_t *psk,size_t size,bool backend_wps_verified,uint64_t now_ms,DrcAssocRequest *out){
 drc_assoc_forget(out);drc_pair_poll(p,now_ms);
 if(!p||p->state!=DRC_WAIT_CREDENTIAL||!out)return false;
 if(!backend_wps_verified||!equal_mac(p->bssid,bssid)||!psk||size!=32||!nonzero(psk,size)){finish(p,DRC_FAILED);return false;}
 static const char hex[]="0123456789abcdef";
 memcpy(out->bssid,p->bssid,6);memcpy(out->psk,psk,32);
 memcpy(out->ssid,"WiiU",4);
 for(unsigned i=0;i<6;i++){out->ssid[4+i*2]=hex[p->bssid[i]>>4];out->ssid[5+i*2]=hex[p->bssid[i]&15];}
 out->ssid[16]='\0';out->require_drc_protection=true;
 p->state=DRC_WAIT_LINK;p->deadline_ms=deadline(now_ms,LINK_TIMEOUT_MS);return true;
}
bool drc_pair_link(DrcPair *p,const DrcLinkReport *r,uint64_t now_ms){
 drc_pair_poll(p,now_ms);
 if(!p||p->state!=DRC_WAIT_LINK||!r)return false;
 static const uint8_t console[]={192,168,1,10};
 /* Same authenticated selected peer, fixed DRC console address and direct
  * interface-bound route. Same subnet alone proves nothing. */
 if(!r->backend_auth_verified||!r->backend_route_bound||!r->binding_generation||r->valid_until_ms<=now_ms||!equal_mac(p->bssid,r->bssid)||
    memcmp(r->peer_ipv4,console,4)||memcmp(r->local_ipv4,console,3)||
    r->local_ipv4[3]==0||r->local_ipv4[3]==10||r->local_ipv4[3]==255){
  finish(p,DRC_FAILED);return false;}
 finish(p,DRC_LINK_READY);p->link_generation=r->binding_generation;memcpy(p->link_bssid,r->bssid,6);
 memcpy(p->link_local,r->local_ipv4,4);memcpy(p->link_peer,r->peer_ipv4,4);
 p->deadline_ms=deadline(now_ms,HANDOFF_TIMEOUT_MS);
 if(p->deadline_ms>r->valid_until_ms)p->deadline_ms=r->valid_until_ms;
 return true;
}

bool drc_pair_take_link(DrcPair *p,const DrcLinkReport *r,uint64_t now_ms){
 drc_pair_poll(p,now_ms);
 if(!p||p->state!=DRC_LINK_READY||!r)return false;
 if(!r->backend_auth_verified||!r->backend_route_bound||
    !r->binding_generation||r->binding_generation!=p->link_generation||
    r->valid_until_ms<=now_ms||memcmp(p->link_bssid,r->bssid,6)||memcmp(p->link_local,r->local_ipv4,4)||
    memcmp(p->link_peer,r->peer_ipv4,4)){finish(p,DRC_FAILED);return false;}
 finish(p,DRC_HANDOFF);return true;
}
