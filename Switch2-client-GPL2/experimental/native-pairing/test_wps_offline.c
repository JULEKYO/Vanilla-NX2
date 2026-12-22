/* SPDX-License-Identifier: GPL-2.0-only
 * In-memory synthetic WPS test only. No sockets, radio, or actual credentials. */
#if !defined(__linux__) || defined(__SWITCH__) || !defined(VANILLA_EXPERIMENTAL_WPS_HOST)
#error "Offline WPS test is Linux-only; never build for Switch"
#endif
#include "utils/includes.h"
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include "utils/common.h"
#include "utils/eloop.h"
#include "utils/wpa_debug.h"
#include "crypto/random.h"
#include "wps/wps.h"
#include "wps/wps_defs.h"
#include "wps/wps_attr_parse.h"
#include <assert.h>
#include "drc_pairing.h"

static const u8 ap_addr[6]={2,0,1,2,3,4};
static const u8 sta_addr[6]={2,0,1,2,3,5};
static const u8 selected[]={221,15,0xa4,0xc0,0xe1,0xf4,0x10,0x41,0,1,1,0x10,0x12,0,2,0,0};
static const u8 symbols[]={0,1,2,3}; /* One fixed artificial user selection. */
static u8 network_key[65]="5555555555555555555555555555555555555555555555555555555555555555";
static const char ssid[]="WiiU020001020304";
struct Result { unsigned credentials,completed; u8 key[32]; };
static int cred(void *ctx,const struct wps_credential *c){
 struct Result *r=ctx;
 if(c->ssid_len!=sizeof(ssid)-1||memcmp(c->ssid,ssid,c->ssid_len)||
    c->auth_type!=WPS_AUTH_WPA2PSK||c->encr_type!=WPS_ENCR_AES||
    c->key_len!=64||memcmp(c->key,network_key,64)||memcmp(c->mac_addr,sta_addr,6))return -1;
 if(hexstr2bin((const char *)c->key,r->key,32)<0)return -1;
 r->credentials++;return 0;
}
static void done(void *ctx,const u8 *mac,const u8 *uuid,const u8 *pin,size_t n){
 struct Result *r=ctx;(void)uuid;(void)pin;
 if(!memcmp(mac,sta_addr,6)&&n==8)r->completed++;
}
static int rf_band(void *ctx){(void)ctx;return WPS_RF_50GHZ;}
static void setup(struct wps_context *c,bool ap){
 memset(c,0,sizeof *c);c->ap=ap;c->wps_state=WPS_STATE_CONFIGURED;
 memcpy(c->dev.mac_addr,ap?ap_addr:sta_addr,6);memset(c->uuid,ap?1:2,16);
 c->dev.device_name="Offline fixture";c->dev.manufacturer="Fixture";
 c->dev.model_name="Fixture";c->dev.model_number="1";c->dev.serial_number="1";
 c->dev.pri_dev_type[1]=1;c->dev.pri_dev_type[2]=0;c->dev.pri_dev_type[3]=0x50;
 c->dev.pri_dev_type[4]=0xf2;c->dev.pri_dev_type[5]=4;c->dev.pri_dev_type[7]=1;
 c->dev.rf_bands=WPS_RF_50GHZ;
 c->rf_band_cb=rf_band;
 c->dev.config_methods=c->config_methods=WPS_CONFIG_DISPLAY|WPS_CONFIG_KEYPAD;
 c->auth_types=c->ap_auth_type=WPS_AUTH_WPA2PSK;
 c->encr_types=c->ap_encr_type=c->encr_types_rsn=WPS_ENCR_AES;
 if(ap){memcpy(c->ssid,ssid,sizeof ssid-1);c->ssid_len=sizeof ssid-1;c->network_key=network_key;c->network_key_len=64;}
}
static void run(int fault,u8 result_key[32]){
 DrcPair p;DrcWpsRequest req;DrcAssocRequest assoc;DrcCandidate c={.frequency_mhz=5180,.beacon_ies=selected,.beacon_len=sizeof selected};
 memcpy(c.bssid,ap_addr,6);drc_pair_init(&p);assert(drc_pair_begin(&p,DRC_CAP_ALL,&c,true,1));assert(drc_pair_pin(&p,symbols,2,&req));
 struct wps_context e,r;setup(&e,false);setup(&r,true);struct Result result={0};
 e.cred_cb=cred;e.cb_ctx=&result;
 struct wps_registrar_config rc={.reg_success_cb=done,.cb_ctx=&result};
 r.registrar=wps_registrar_init(&r,&rc);assert(r.registrar);
 assert(wps_registrar_add_pin(r.registrar,sta_addr,e.uuid,(const u8*)req.pin,8,60)==0);
 /* Wrong-PIN case uses one deliberate incorrect fixture, not retry/enumeration. */
 if(fault==1)req.pin[0]='3';
 struct wps_config ec={.wps=&e,.pin=(const u8*)req.pin,.pin_len=8,.dev_pw_id=DEV_PW_DEFAULT};
 struct wps_config rs={.wps=&r,.registrar=1,.peer_addr=sta_addr};
 struct wps_data *en=wps_init(&ec),*reg=wps_init(&rs);assert(en&&reg);drc_wps_forget(&req);
 bool success=false;unsigned messages=0;
 for(unsigned i=0;i<10;i++){
   enum wsc_op_code op;struct wpabuf *m=wps_get_msg(en,&op);if(!m)break;
   if(wpabuf_len(m)>4096){wpabuf_clear_free(m);break;}
   enum wps_process_res rr=wps_process_msg(reg,op,m);wpabuf_clear_free(m);messages++;
   if(rr==WPS_DONE){success=true;break;}if(rr!=WPS_CONTINUE)break;
   m=wps_get_msg(reg,&op);if(!m)break;
   if(wpabuf_len(m)>4096){wpabuf_clear_free(m);break;}
   /* Synthetic malformed truncation in M2 only; no altered auth algorithm. */
   if(fault==2&&i==0)m->used=1;
   if(fault==3&&i==0){
     struct wps_parse_attr attr;assert(wps_parse_msg(m,&attr)==0&&attr.authenticator);
     /* A synthetic in-memory M2 whose authenticator fails verification. */
     ((u8*)attr.authenticator)[0]^=1;
   }
   rr=wps_process_msg(en,op,m);wpabuf_clear_free(m);messages++;
   if(rr!=WPS_CONTINUE)break;
 }
 if(!fault){assert(success&&messages==9&&result.credentials==1&&result.completed==1);
   assert(drc_pair_credentials(&p,ap_addr,result.key,32,true,3,&assoc));assert(p.state==DRC_WAIT_LINK);
   assert(!strcmp(assoc.ssid,ssid)&&assoc.require_drc_protection);drc_assoc_forget(&assoc);
   if(result_key)memcpy(result_key,result.key,32);
 }else{assert(!success&&!result.credentials&&!result.completed);drc_pair_cancel(&p);}
 assert(p.state!=DRC_LINK_READY);drc_pair_cancel(&p);
 forced_memzero(result.key,sizeof result.key);wps_deinit(en);wps_deinit(reg);wps_registrar_deinit(r.registrar);
}
/* Linux process-local guard: the process dies if any network socket can be
 * created or connected. This is a fixed fixture, not a general sandbox. */
static void deny_network(void){
 #define BLOCK_SYSCALL(n) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,(n),0,1), BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS)
 struct sock_filter code[]={
   BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,nr)),
   BLOCK_SYSCALL(SYS_socket),BLOCK_SYSCALL(SYS_socketpair),BLOCK_SYSCALL(SYS_connect),
   BLOCK_SYSCALL(SYS_bind),BLOCK_SYSCALL(SYS_listen),BLOCK_SYSCALL(SYS_accept),BLOCK_SYSCALL(SYS_accept4),
   BLOCK_SYSCALL(SYS_sendto),BLOCK_SYSCALL(SYS_recvfrom),BLOCK_SYSCALL(SYS_sendmsg),BLOCK_SYSCALL(SYS_recvmsg),
   BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)
 };
 struct sock_fprog prog={.len=sizeof(code)/sizeof(code[0]),.filter=code};
 assert(prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)==0);
 assert(prctl(PR_SET_SECCOMP,SECCOMP_MODE_FILTER,&prog)==0);
 #undef BLOCK_SYSCALL
}
#if defined(VANILLA_EXPERIMENTAL_WPS_EMBED)
/* For the separate offline RSN fixture only: one known synthetic enrollee
 * registration can pass the actual validated callback key in memory. */
void drc_fixture_wps_credential(u8 result_key[32]){assert(result_key);run(0,result_key);}
#if defined(VANILLA_EXPERIMENTAL_CHAIN_HOST)
void drc_fixture_wps_rejected_symbol(void){run(1,NULL);}
#endif
#else
int main(void){
 deny_network();
 wpa_debug_level=MSG_ERROR+1;wpa_debug_show_keys=0;
 assert(eloop_init()==0);random_init(NULL);run(0,NULL);run(1,NULL);run(2,NULL);run(3,NULL);random_deinit();eloop_destroy();
 puts("PASS: real pinned DRC WPS enrollee/registrar M1-M8+Done, credential exact, wrong PIN, truncated M2 and invalid authenticator rejected, no LINK_READY");return 0;
}

#endif
