/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef USB_RO_PROBE_H
#define USB_RO_PROBE_H
#include <stdbool.h>
#include <stdint.h>
enum { MEDIA_TEK_VID=0x0e8d, MAX_IFS=64 };
typedef enum { NOT_RUN, FAILED, MATCH, NO_MATCH, INCOMPLETE } State;
typedef struct { State state; unsigned matches; } Summary;
typedef struct { Summary all, available; } Probe;
typedef bool (*Init)(void);
typedef void (*Exit)(void);
typedef bool (*Query)(bool available, uint16_t vendor, uint16_t *vids, unsigned cap, int *n);
static inline Summary summarize(bool ok,const uint16_t *vid,int n) {
 if(!ok||n<0)return (Summary){FAILED,0};
 if(n>MAX_IFS)return (Summary){INCOMPLETE,0};
 unsigned count=0; for(int i=0;i<n;i++)if(vid[i]==MEDIA_TEK_VID)count++;
 // Full buffer might be truncated. Never infer absence in an incomplete query.
 if(n==MAX_IFS)return (Summary){INCOMPLETE,count};
 return (Summary){count?MATCH:NO_MATCH,count};
}
static inline Probe probe(bool user_pressed_a,Init init,Exit exit,Query query) {
 Probe r={0};
 if(!user_pressed_a)return r;
 if(!init()){r.all.state=r.available.state=FAILED;return r;}
 uint16_t vid[MAX_IFS]={0}; int n=0;
 bool ok=query(false,MEDIA_TEK_VID,vid,MAX_IFS,&n);
 r.all=summarize(ok,vid,n);
 for(unsigned i=0;i<MAX_IFS;i++)vid[i]=0;
 n=0;
 ok=query(true,MEDIA_TEK_VID,vid,MAX_IFS,&n);
 r.available=summarize(ok,vid,n);
 exit();return r;
}
#endif
