// SPDX-License-Identifier: GPL-2.0-only
#define _POSIX_C_SOURCE 200809L
#include "settings.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

/* Two slots retain a valid config if SD/FAT refuses rename-overwrite or
 * power is lost while writing the inactive file. Explicit wire format:
 * VNX5(4), generation LE(4), addresses network order(12), region/paired/
 * backend/filter(4), local Vanilla Pipe tuple(39), CRC32 LE over preceding bytes(4).
 * Only the existing upstream pairing tuple can carry a private key, and
 * only when paired. Never print/export that tuple. FAT has no user ACL. */
enum { CURRENT_SIZE=67, PATH_CAP=512, PIPE=2, LAN=1, BACKEND_COUNT=4 };
static uint32_t get32(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void put32(uint8_t*p,uint32_t v){p[0]=v;p[1]=v>>8;p[2]=v>>16;p[3]=v>>24;}
static uint32_t crc32_bytes(const uint8_t*p,size_t n){
    uint32_t c=0xffffffff;
    while(n--){c^=*p++;for(int i=0;i<8;i++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}
    return c^0xffffffff;
}
static bool private_address(uint32_t addr){uint32_t x=ntohl(addr);return (x>>24)==10||(x>>20)==0xac1||(x>>16)==0xc0a8;}
static bool nonzero(const void*p,size_t n){const uint8_t*b=p;while(n--)if(*b++)return true;return false;}
static void clean(SavedSettings*s){
    if(!private_address(s->server))s->server=0;
    if(!private_address(s->wiiu_server))s->wiiu_server=0;
    if(!private_address(s->cemu_server))s->cemu_server=0;
    if(s->region>6)s->region=VANILLA_REGION_EUROPE;
    if(s->backend>=BACKEND_COUNT)s->backend=LAN;
    if(!s->server||!s->paired||!nonzero(&s->pairing.bssid,6)||!nonzero(&s->pairing.psk,32)){
        s->paired=false;memset(&s->pairing,0,sizeof s->pairing);
    }
}
void settings_defaults(SavedSettings*s){*s=(SavedSettings){.region=VANILLA_REGION_EUROPE,.backend=LAN,.sharp_filter=true};}
static bool path_for(char*out,const char*base,const char*suffix){
    int n=snprintf(out,PATH_CAP,"%s%s",base,suffix);return n>=0&&(size_t)n<PATH_CAP;
}
static void write_pair(uint8_t*p,const vanilla_connection_t*pairing){
    memcpy(p,&pairing->bssid,6);memcpy(p+6,&pairing->psk,32);p[38]=pairing->region;
}
static void read_pair(vanilla_connection_t*p,const uint8_t*data){
    memset(p,0,sizeof *p);memcpy(&p->bssid,data,6);memcpy(&p->psk,data+6,32);p->region=data[38];
}
static void encode(uint8_t*d,const SavedSettings*saved,uint32_t gen){
    SavedSettings s=*saved;clean(&s);
    memcpy(d,"VNX5",4);put32(d+4,gen);
    memcpy(d+8,&s.server,4);memcpy(d+12,&s.wiiu_server,4);memcpy(d+16,&s.cemu_server,4);
    d[20]=s.region;d[21]=s.paired?1:0;d[22]=s.backend;d[23]=s.sharp_filter?1:0;write_pair(d+24,&s.pairing);
    put32(d+63,crc32_bytes(d,63));
}
static bool decode_current(const uint8_t*d,size_t n,SavedSettings*s,uint32_t*gen){
    if(n!=CURRENT_SIZE||memcmp(d,"VNX5",4)||get32(d+63)!=crc32_bytes(d,63)||
       d[20]>6||d[21]>1||d[22]>=BACKEND_COUNT||d[23]>1)return false;
    settings_defaults(s);*gen=get32(d+4);
    memcpy(&s->server,d+8,4);memcpy(&s->wiiu_server,d+12,4);memcpy(&s->cemu_server,d+16,4);
    s->region=d[20];s->paired=d[21]!=0;s->backend=d[22];s->sharp_filter=d[23]!=0;read_pair(&s->pairing,d+24);
    clean(s);return true;
}
static bool decode_legacy(const uint8_t*d,size_t n,SavedSettings*s){
    if(n<4)return false;
    int version=!memcmp(d,"VNX2",4)?2:!memcmp(d,"VNX3",4)?3:!memcmp(d,"VNX4",4)?4:0;
    size_t expected=version==2?49:version==3?54:version==4?58:0;
    if(!version||n!=expected)return false;
    size_t o=4;settings_defaults(s);
    memcpy(&s->server,d+o,4);o+=4;
    if(version>=3){memcpy(&s->wiiu_server,d+o,4);o+=4;}
    if(version>=4){memcpy(&s->cemu_server,d+o,4);o+=4;}
    unsigned region=d[o++],paired=d[o++],backend=version==2?PIPE:d[o++];
    if(region>6||paired>1||backend>=BACKEND_COUNT)return false;
    s->region=region;s->paired=paired!=0;s->backend=backend;read_pair(&s->pairing,d+o);
    clean(s);return true;
}
/* Returns 1=read, 0=not found, -1=unreadable/oversize. */
static int read_file(const char*path,uint8_t*d,size_t cap,size_t*n){
    FILE*f=fopen(path,"rb");if(!f)return errno==ENOENT?0:-1;
    *n=fread(d,1,cap,f);bool ok=!ferror(f);
    if(*n==cap){int extra=fgetc(f);if(extra!=EOF||ferror(f))ok=false;}
    if(fclose(f)!=0)ok=false;
    return ok?1:-1;
}
static bool read_slot(const char*path,SavedSettings*s,uint32_t*gen){
    uint8_t data[CURRENT_SIZE];size_t n=0;
    return read_file(path,data,sizeof data,&n)==1&&decode_current(data,n,s,gen);
}
SettingsLoad settings_load(const char*base,SavedSettings*s,SettingsJournal*j){
    settings_defaults(s);*j=(SettingsJournal){.slot=-1,.generation=0};
    char p[2][PATH_CAP];
    if(!path_for(p[0],base,".a")||!path_for(p[1],base,".b"))return SETTINGS_DAMAGED;
    SavedSettings slots[2];uint32_t gen[2]={0};
    bool a=read_slot(p[0],&slots[0],&gen[0]),b=read_slot(p[1],&slots[1],&gen[1]);
    if(a||b){
        int which=!a?1:!b?0:(int32_t)(gen[1]-gen[0])>0?1:0;
        *s=slots[which];j->slot=which;j->generation=gen[which];return SETTINGS_CURRENT;
    }
    uint8_t data[CURRENT_SIZE];size_t n=0;int status=read_file(base,data,sizeof data,&n);
    if(status==1&&decode_legacy(data,n,s))return SETTINGS_LEGACY;
    struct stat st;bool broken=status!=0||stat(p[0],&st)==0||stat(p[1],&st)==0;
    settings_defaults(s);return broken?SETTINGS_DAMAGED:SETTINGS_DEFAULT;
}
static bool write_temp(const char*path,const uint8_t*data,size_t size){
    if(unlink(path)!=0&&errno!=ENOENT)return false;
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return false;
    FILE*f=fdopen(fd,"wb");if(!f){close(fd);unlink(path);return false;}
    bool ok=fwrite(data,1,size,f)==size&&fflush(f)==0;
    if(ok&&fsync(fd)!=0&&errno!=ENOSYS&&errno!=EINVAL
#ifdef ENOTSUP
       &&errno!=ENOTSUP
#endif
    )ok=false;
    if(fclose(f)!=0)ok=false;
    if(!ok)unlink(path);
    return ok;
}
bool settings_save(const char*base,const SavedSettings*s,SettingsJournal*j){
    int slot=j->slot==0?1:0;char target[PATH_CAP],temp[PATH_CAP];
    if(!path_for(target,base,slot?".b":".a")||!path_for(temp,base,slot?".b.tmp":".a.tmp"))return false;
    uint32_t generation=j->generation+1u;
    uint8_t data[CURRENT_SIZE];encode(data,s,generation);
    if(!write_temp(temp,data,sizeof data))return false;
    /* If FAT refuses overwrite, only discard the INACTIVE old slot. */
    if(rename(temp,target)!=0){
        if(unlink(target)!=0||rename(temp,target)!=0){unlink(temp);return false;}
    }
    uint8_t verify[CURRENT_SIZE];size_t n=0;
    if(read_file(target,verify,sizeof verify,&n)!=1||n!=sizeof data||memcmp(data,verify,n))return false;
    j->slot=slot;j->generation=generation;return true;
}
