/* SPDX-License-Identifier: GPL-2.0-only
 * Local two-session diagnostic rotation. Call only once a genuine frame has
 * been displayed, never on a failed connection or diagnostic repaint. */
#ifndef VANILLA_STREAM_LOG_H
#define VANILLA_STREAM_LOG_H
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
static inline int stream_log_exists(const char *p){
 struct stat st;
 if(stat(p,&st)==0)return S_ISREG(st.st_mode)?1:-1;
 return errno==ENOENT?0:-1;
}
static inline FILE *stream_log_begin(const char *current,const char *previous,
 const char *staging,const char *header,size_t limit,size_t *written){
 *written=0;
 size_t n=strlen(header);
 if(n>limit||stream_log_exists(current)<0||stream_log_exists(previous)<0||stream_log_exists(staging)<0)return NULL;
 FILE *f=fopen(staging,"wb");
 if(!f)return NULL;
 bool ok=fwrite(header,1,n,f)==n&&fflush(f)==0;
 if(fclose(f)!=0)ok=false;
 if(!ok){(void)remove(staging);return NULL;}
 int old=stream_log_exists(current);
 if(old<0){(void)remove(staging);return NULL;}
 if(old){
   int prior=stream_log_exists(previous);
   if(prior<0||(prior&&remove(previous)!=0)||rename(current,previous)!=0){
     (void)remove(staging);return NULL;
   }
 }
 if(rename(staging,current)!=0){
   if(old)(void)rename(previous,current);
   (void)remove(staging);return NULL;
 }
 f=fopen(current,"ab");
 if(f)*written=n;
 return f;
}
static inline bool stream_log_append(FILE *f,const char *line,size_t n,size_t limit,size_t *written){
 if(!f||*written>limit||n>limit-*written)return false;
 if(fwrite(line,1,n,f)!=n||fflush(f)!=0)return false;
 *written+=n;return true;
}
#endif
