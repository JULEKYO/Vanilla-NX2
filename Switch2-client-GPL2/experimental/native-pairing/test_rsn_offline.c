/* SPDX-License-Identifier: GPL-2.0-only
 * Synthetic, in-memory protocol fixture. No radio, actual peers or secrets. */
#if !defined(__linux__) || defined(__SWITCH__) || !defined(VANILLA_EXPERIMENTAL_RSN_HOST)
#error "Offline RSN test is Linux-only; never build for Switch"
#endif
#include "utils/includes.h"
#include "utils/common.h"
#include "utils/eloop.h"
#include "utils/wpa_debug.h"
#include "crypto/random.h"
#include "ap/wpa_auth.h"
#include "ap/wpa_auth_i.h"
#include "rsn_supp/wpa.h"
#include "common/ieee802_11_defs.h"
#include <assert.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>

static const u8 ap_addr[6]={2,0,1,2,3,4},sta_addr[6]={2,0,1,2,3,5};
static const char ssid[]="WiiU020001020304";
void drc_fixture_wps_credential(u8 result_key[32]);
#ifdef VANILLA_EXPERIMENTAL_CHAIN_HOST
#include "synthetic_chain_proof.h"
#include <sys/stat.h>
void drc_fixture_wps_rejected_symbol(void);
static void prove_fixtures(const u8 credential[32]){
 const u8 symbols[4]={0,1,2,3};struct stat st;
 /* Reject files/terminals/sockets and use only the anonymous pipe supplied
  * by the test parent. Nothing is printed or stored. */
 assert(fstat(FIXTURE_PROOF_FD,&st)==0&&S_ISFIFO(st.st_mode));
 u8 proof[FIXTURE_PROOF_SIZE];fixture_encode(proof,ap_addr,symbols,credential);
 ssize_t n=write(FIXTURE_PROOF_FD,proof,sizeof proof);fixture_forget(proof,sizeof proof);
 assert(n==FIXTURE_PROOF_SIZE);close(FIXTURE_PROOF_FD);
}
#endif
struct Frame { bool to_ap; size_t len; u8 data[2048]; };
struct Pair { struct wpa_authenticator *group; struct wpa_state_machine *ap; struct wpa_sm *sta;
  enum wpa_states state; bool authorized,failed; u8 key[32],ap_tk[16],sta_tk[16],ap_gtk[16],sta_gtk[16],m3_gtk[16];
  unsigned ap_tk_count,sta_tk_count,ap_gtk_count,sta_gtk_count,read,write;
  struct Frame frames[12]; };
static void deny_network(void){
 #define BLOCK(n) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,(n),0,1),BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS)
 struct sock_filter code[]={BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,nr)),
 BLOCK(SYS_socket),BLOCK(SYS_socketpair),BLOCK(SYS_connect),BLOCK(SYS_bind),BLOCK(SYS_listen),
 BLOCK(SYS_accept),BLOCK(SYS_accept4),BLOCK(SYS_sendto),BLOCK(SYS_recvfrom),BLOCK(SYS_sendmsg),BLOCK(SYS_recvmsg),
 BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)};
 struct sock_fprog prog={.len=sizeof(code)/sizeof(code[0]),.filter=code};
 assert(prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)==0&&prctl(PR_SET_SECCOMP,SECCOMP_MODE_FILTER,&prog)==0);
 #undef BLOCK
}
static int queue(struct Pair *p,bool to_ap,const u8 *buf,size_t len){
 if(!len||len>sizeof p->frames[0].data||p->write>=12){p->failed=true;return -1;}
 struct Frame *f=&p->frames[p->write++];f->to_ap=to_ap;f->len=len;memcpy(f->data,buf,len);return 0;
}
static int ap_send(void *ctx,const u8 *addr,const u8 *buf,size_t len,int enc){
 (void)enc;assert(!memcmp(addr,sta_addr,6));struct Pair *p=ctx;if(p->write==2){memcpy(p->m3_gtk,p->ap->group->GTK[p->ap->group->GN-1],16);}return queue(ctx,false,buf,len);
}
static int sta_send(void *ctx,const u8 *addr,u16 proto,const u8 *buf,size_t len){
 assert(!memcmp(addr,ap_addr,6)&&proto==ETH_P_EAPOL);return queue(ctx,true,buf,len);
}
static const u8 *ap_psk(void *ctx,const u8 *addr,const u8 *p2p,const u8 *prev,size_t *len,int *vlan){
 (void)p2p;assert(!memcmp(addr,sta_addr,6));if(prev)return NULL;
 if(len)*len=32;if(vlan)*vlan=0;return ((struct Pair*)ctx)->key;
}
static int ap_key(void *ctx,int vlan,enum wpa_alg alg,const u8 *addr,int idx,u8 *key,size_t len,enum key_flag flag){
 (void)vlan;(void)flag;struct Pair *p=ctx;
 if(alg==WPA_ALG_CCMP&&len==16){if(idx==0&&addr&&!memcmp(addr,sta_addr,6)){if(p->ap_tk_count)assert(!memcmp(p->ap_tk,key,16));memcpy(p->ap_tk,key,16);p->ap_tk_count++;}
 else if(idx>0){memcpy(p->ap_gtk,key,16);p->ap_gtk_count++;}}
 return 0;
}
static int sta_key(void *ctx,int link,enum wpa_alg alg,const u8 *addr,int idx,int tx,const u8 *seq,size_t seqn,const u8 *key,size_t len,enum key_flag flag){
 (void)link;(void)tx;(void)seq;(void)seqn;(void)flag;struct Pair *p=ctx;
 if(alg==WPA_ALG_CCMP&&len==16){if(idx==0&&addr&&!memcmp(addr,ap_addr,6)){if(p->sta_tk_count)assert(!memcmp(p->sta_tk,key,16));memcpy(p->sta_tk,key,16);p->sta_tk_count++;}
 else if(idx>0){memcpy(p->sta_gtk,key,16);p->sta_gtk_count++;}}
 return 0;
}
static void ap_eapol(void *ctx,const u8 *addr,wpa_eapol_variable var,int v){
 (void)addr;if(var==WPA_EAPOL_authorized)((struct Pair*)ctx)->authorized=v!=0;
}
static void ap_disconnect(void *ctx,const u8 *addr,u16 reason){(void)addr;(void)reason;((struct Pair*)ctx)->failed=true;}
static void sta_deauth(void *ctx,u16 reason){(void)reason;((struct Pair*)ctx)->failed=true;}
static void sta_set_state(void *ctx,enum wpa_states s){((struct Pair*)ctx)->state=s;}
static enum wpa_states sta_state(void *ctx){return ((struct Pair*)ctx)->state;}
static int sta_bssid(void *ctx,u8 *b){(void)ctx;memcpy(b,ap_addr,6);return 0;}
static void *sta_network(void *ctx){return ctx;}
static void sta_cancel(void *ctx){(void)ctx;}
static int sta_protect(void *ctx,const u8 *addr,int prot,int type){(void)ctx;(void)addr;(void)prot;(void)type;return 0;}
static int sta_beacon(void *ctx){struct Pair*p=ctx;size_t n;const u8*ie=wpa_auth_get_wpa_ie(p->group,&n);return wpa_sm_set_ap_rsn_ie(p->sta,ie,n);}
static u8 *sta_alloc(void *ctx,u8 type,const void *data,u16 n,size_t *len,void **pos){
 (void)ctx;*len=sizeof(struct ieee802_1x_hdr)+n;struct ieee802_1x_hdr *h=os_zalloc(*len);if(!h)return NULL;
 h->version=2;h->type=type;h->length=host_to_be16(n);if(data)memcpy(h+1,data,n);if(pos)*pos=h+1;return (u8*)h;
}
static void test_vector(void){
 /* Independent fixed fixture reference for KCK, KEK and TK, computed from
  * the upstream derivation specification using Python's standard HMAC-SHA1. */
 static const char expected[]="f1ca716fb5ba175403ef328e2982b9c91f19df09494c8956e5efe87d276cb5fe7b29eebe7fff21efefbd245756b04a25";
 u8 pmk[32],n1[32],n2[32],want[48];struct wpa_ptk ptk={0};
 memset(pmk,0x55,32);memset(n1,0x11,32);memset(n2,0x22,32);assert(hexstr2bin(expected,want,48)==0);
 assert(wpa_pmk_to_ptk(pmk,32,"Pairwise key expansion",ap_addr,sta_addr,n1,n2,&ptk,WPA_KEY_MGMT_PSK,WPA_CIPHER_CCMP,NULL,0,0)==0);
 assert(ptk.kck_len==16&&ptk.kek_len==16&&ptk.tk_len==16);
 assert(!memcmp(ptk.kck,want,16)&&!memcmp(ptk.kek,want+16,16)&&!memcmp(ptk.tk,want+32,16));
 forced_memzero(pmk,sizeof pmk);forced_memzero(want,sizeof want);forced_memzero(&ptk,sizeof ptk);
}
static void run(int fault,const u8 credential[32]){
 struct Pair p={0};memcpy(p.key,credential,32);p.state=WPA_ASSOCIATED;
 struct wpa_auth_config conf={.wpa=2,.wpa_key_mgmt=WPA_KEY_MGMT_PSK,.wpa_pairwise=WPA_CIPHER_CCMP,
  .rsn_pairwise=WPA_CIPHER_CCMP,.wpa_group=WPA_CIPHER_CCMP,.eapol_version=2,.wpa_group_update_count=4,.wpa_pairwise_update_count=4};
 memcpy(conf.ssid,ssid,sizeof ssid-1);conf.ssid_len=sizeof ssid-1;
 struct wpa_auth_callbacks ac={.send_eapol=ap_send,.get_psk=ap_psk,.set_key=ap_key,.set_eapol=ap_eapol,.disconnect=ap_disconnect};
 p.group=wpa_init(ap_addr,&conf,&ac,&p);assert(p.group);
 struct wpa_sm_ctx *sc=os_zalloc(sizeof *sc);assert(sc);
 *sc=(struct wpa_sm_ctx){.ctx=&p,.msg_ctx=&p,.set_state=sta_set_state,.get_state=sta_state,.get_bssid=sta_bssid,
 .ether_send=sta_send,.get_beacon_ie=sta_beacon,.alloc_eapol=sta_alloc,.set_key=sta_key,.mlme_setprotection=sta_protect,
 .cancel_auth_timeout=sta_cancel,.get_network_ctx=sta_network,.deauthenticate=sta_deauth};
 p.sta=wpa_sm_init(sc);assert(p.sta);wpa_sm_set_own_addr(p.sta,sta_addr);
 wpa_sm_set_param(p.sta,WPA_PARAM_RSN_ENABLED,1);wpa_sm_set_param(p.sta,WPA_PARAM_PROTO,WPA_PROTO_RSN);
 wpa_sm_set_param(p.sta,WPA_PARAM_PAIRWISE,WPA_CIPHER_CCMP);wpa_sm_set_param(p.sta,WPA_PARAM_GROUP,WPA_CIPHER_CCMP);
 wpa_sm_set_param(p.sta,WPA_PARAM_KEY_MGMT,WPA_KEY_MGMT_PSK);
 u8 pmk[32];memcpy(pmk,p.key,32);if(fault==1)pmk[0]^=1;wpa_sm_set_pmk(p.sta,pmk,sizeof pmk,NULL,NULL);forced_memzero(pmk,sizeof pmk);
 u8 ie[80];size_t n=sizeof ie;assert(wpa_sm_set_assoc_wpa_ie_default(p.sta,ie,&n)==0);
 struct wpa_ie_data parsed;assert(wpa_parse_wpa_ie_rsn(ie,n,&parsed)==0&&parsed.pairwise_cipher==WPA_CIPHER_CCMP&&parsed.key_mgmt==WPA_KEY_MGMT_PSK);
 const u8 drc_ccmp[]={0xa4,0xc0,0xe1,4},drc_psk[]={0xa4,0xc0,0xe1,2};
 assert(memmem(ie,n,drc_ccmp,4)&&memmem(ie,n,drc_psk,4));
 assert(sta_beacon(&p)==0);wpa_sm_notify_assoc(p.sta,ap_addr);
 p.ap=wpa_auth_sta_init(p.group,sta_addr,NULL);assert(p.ap);
 if(fault==4){
   /* One ordinary (not DRC) suite selector on a synthetic fixture must
    * fail rather than be silently accepted by our pinned DRC parser. */
   u8 *selector=memmem(ie,n,drc_psk,4);assert(selector);selector[0]=0;selector[1]=0x0f;selector[2]=0xac;
   assert(wpa_validate_wpa_ie(p.group,p.ap,5180,ie,n,NULL,0,NULL,0,NULL,0,NULL,false)!=WPA_IE_OK);
   assert(!p.authorized&&!p.write&&!p.ap_tk_count&&!p.sta_tk_count&&p.state!=WPA_COMPLETED);
   goto cleanup;
 }
 assert(wpa_validate_wpa_ie(p.group,p.ap,5180,ie,n,NULL,0,NULL,0,NULL,0,NULL,false)==WPA_IE_OK);
 assert(wpa_auth_sm_event(p.ap,WPA_ASSOC)==0);assert(wpa_auth_sta_associated(p.group,p.ap)==0);
 while(p.read<p.write&&!p.failed){struct Frame *f=&p.frames[p.read++];
   if(fault==2&&p.read==2){/* Deliberately truncate synthetic M2. */ f->len=sizeof(struct ieee802_1x_hdr);}
   if(fault==3&&p.read==2){/* One invalid MIC on synthetic M2. */
     size_t mic=sizeof(struct ieee802_1x_hdr)+sizeof(struct wpa_eapol_key);assert(f->len>=mic+16);f->data[mic]^=1;
   }
   if(f->to_ap)wpa_receive(p.group,p.ap,f->data,f->len);
   else wpa_sm_rx_eapol(p.sta,ap_addr,f->data,f->len,FRAME_ENCRYPTION_UNKNOWN);
 }
 if(!fault){assert(p.read==4&&p.write==4&&p.authorized&&p.state==WPA_COMPLETED&&!p.failed);
   assert(p.ap_tk_count>=1&&p.sta_tk_count>=1&&p.ap_gtk_count>=1&&p.sta_gtk_count==1);
   assert(!memcmp(p.ap_tk,p.sta_tk,16)&&!memcmp(p.m3_gtk,p.sta_gtk,16));
 }else assert(!p.authorized&&p.state!=WPA_COMPLETED&&!p.ap_tk_count&&!p.sta_tk_count);
cleanup:
 wpa_sm_deinit(p.sta);wpa_auth_sta_deinit(p.ap);wpa_deinit(p.group);forced_memzero(&p,sizeof p);
}
int main(int argc,char **argv){
 deny_network();wpa_debug_level=MSG_ERROR+1;wpa_debug_show_keys=0;assert(eloop_init()==0);random_init(NULL);
 u8 credential[32]={0};
#ifdef VANILLA_EXPERIMENTAL_CHAIN_HOST
 if(argc==2){
   if(!strcmp(argv[1],"--reject-symbol")){drc_fixture_wps_rejected_symbol();}
   else if(!strcmp(argv[1],"--reject-rsn")){drc_fixture_wps_credential(credential);run(1,credential);}
   else if(!strcmp(argv[1],"--fixture-proof")){drc_fixture_wps_credential(credential);test_vector();run(0,credential);prove_fixtures(credential);}
   else return 2;
   forced_memzero(credential,sizeof credential);random_deinit();eloop_destroy();return 0;
 }
#endif
 (void)argv;assert(argc==1);drc_fixture_wps_credential(credential);test_vector();run(0,credential);run(1,credential);run(2,credential);run(3,credential);run(4,credential);
 forced_memzero(credential,sizeof credential);random_deinit();eloop_destroy();puts("PASS: real DRC RSN 4-way handshake, matching synthetic pairwise keys and M3 group key delivery, known PTK vector; wrong PMK, truncated EAPOL, invalid MIC and ordinary AKM rejected");return 0;
}
