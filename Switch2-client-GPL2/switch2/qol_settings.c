/* SPDX-License-Identifier: GPL-2.0-only */
#define _POSIX_C_SOURCE 200809L
#include "qol_settings.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
/* Separate journal avoids touching old VNX5/native pairing data, and permits
 * downgrading with addresses/credentials and the legacy filter still intact.
 * VNQ1(4), generation LE(4), filter/fps/volume/menu_music(4), CRC32 LE(4).
 */
enum {SIZE=16,PATH_CAP=512};
static uint32_t get32(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void put32(uint8_t*p,uint32_t v){p[0]=v;p[1]=v>>8;p[2]=v>>16;p[3]=v>>24;}
static uint32_t crc32_bytes(const uint8_t*p,size_t n){
 uint32_t c=0xffffffff;
 while(n--){c^=*p++;for(int i=0;i<8;i++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}
 return c^0xffffffff;
}
static bool path_for(char*out,const char*base,const char*suffix){
 int n=snprintf(out,PATH_CAP,"%s%s",base,suffix);return n>=0&&(size_t)n<PATH_CAP;
}
static int read_slot(const char*path,QolSettings*s,uint32_t*gen){
 FILE*f=fopen(path,"rb");if(!f)return errno==ENOENT?0:-1;
 uint8_t d[SIZE];size_t n=fread(d,1,sizeof d,f);bool ok=n==sizeof d&&fgetc(f)==EOF&&!ferror(f);
 if(fclose(f)!=0)ok=false;
 if(!ok||memcmp(d,"VNQ1",4)||get32(d+12)!=crc32_bytes(d,12)||d[11]>1)return -1;
 *s=(QolSettings){.filter=d[8],.fps=d[9],.volume=d[10],.menu_music=d[11]!=0};*gen=get32(d+4);
 return qol_valid(s)?1:-1;
}
QolLoad qol_load(const char*base,bool legacy_sharp,QolSettings*s,QolJournal*j){
 *s=qol_defaults(legacy_sharp);*j=(QolJournal){.slot=-1,.generation=0};
 char p[2][PATH_CAP];
 if(!path_for(p[0],base,".a")||!path_for(p[1],base,".b"))return QOL_LOAD_DAMAGED;
 QolSettings a[2];uint32_t g[2]={0};
 int x=read_slot(p[0],&a[0],&g[0]),y=read_slot(p[1],&a[1],&g[1]);
 if(x==1||y==1){int i=x!=1?1:y!=1?0:(int32_t)(g[1]-g[0])>0?1:0;*s=a[i];j->slot=i;j->generation=g[i];return QOL_LOAD_CURRENT;}
 return x<0||y<0?QOL_LOAD_DAMAGED:QOL_LOAD_DEFAULT;
}
bool qol_save(const char*base,const QolSettings*s,QolJournal*j){
 if(!qol_valid(s))return false;
 int slot=j->slot==0?1:0;char target[PATH_CAP],temp[PATH_CAP];
 if(!path_for(target,base,slot?".b":".a")||!path_for(temp,base,slot?".b.tmp":".a.tmp"))return false;
 uint32_t gen=j->generation+1u;uint8_t d[SIZE];
 memcpy(d,"VNQ1",4);put32(d+4,gen);d[8]=s->filter;d[9]=s->fps;d[10]=s->volume;d[11]=s->menu_music?1:0;put32(d+12,crc32_bytes(d,12));
 if(unlink(temp)!=0&&errno!=ENOENT)return false;
 int fd=open(temp,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return false;
 FILE*f=fdopen(fd,"wb");if(!f){close(fd);unlink(temp);return false;}
 bool ok=fwrite(d,1,sizeof d,f)==sizeof d&&fflush(f)==0;
 if(ok&&fsync(fd)!=0&&errno!=ENOSYS&&errno!=EINVAL
#ifdef ENOTSUP
 &&errno!=ENOTSUP
#endif
 )ok=false;
 if(fclose(f)!=0)ok=false;
 if(!ok){unlink(temp);return false;}
 if(rename(temp,target)!=0){if(unlink(target)!=0||rename(temp,target)!=0){unlink(temp);return false;}}
 QolSettings v;uint32_t got;
 if(read_slot(target,&v,&got)!=1||got!=gen||v.filter!=s->filter||v.fps!=s->fps||v.volume!=s->volume||v.menu_music!=s->menu_music)return false;
 j->slot=slot;j->generation=gen;return true;
}
