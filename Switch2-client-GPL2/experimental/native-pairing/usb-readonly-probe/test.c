/* SPDX-License-Identifier: GPL-2.0-only */
#include "probe.h"
#include <assert.h>
#include <stdio.h>
static int calls,mode;static bool i(void){calls++;return mode!=1;}static void e(void){calls++;}
static bool q(bool available,uint16_t vendor,uint16_t *v,unsigned cap,int *n){
 calls++;assert(vendor==MEDIA_TEK_VID&&cap==MAX_IFS);
 if(mode==2)return false;
 if(mode==3){*n=MAX_IFS+1;return true;}
 if(mode==4){*n=MAX_IFS;v[0]=MEDIA_TEK_VID;return true;}
 if(mode==5){*n=1;v[0]=1234;return true;}
 if(available){*n=0;return true;}
 *n=2;v[0]=MEDIA_TEK_VID;v[1]=MEDIA_TEK_VID;return true;
}
int main(void){
 Probe p=probe(false,i,e,q);assert(calls==0&&p.all.state==NOT_RUN);
 p=probe(true,i,e,q);assert(calls==4&&p.all.state==MATCH&&p.all.matches==2&&p.available.state==NO_MATCH);
 mode=1;calls=0;p=probe(true,i,e,q);assert(calls==1&&p.all.state==FAILED&&p.available.state==FAILED);
 mode=2;calls=0;p=probe(true,i,e,q);assert(calls==4&&p.all.state==FAILED&&p.available.state==FAILED);
 mode=3;p=probe(true,i,e,q);assert(p.all.state==INCOMPLETE&&p.all.matches==0);
 mode=4;p=probe(true,i,e,q);assert(p.all.state==INCOMPLETE&&p.all.matches==1);
 mode=5;p=probe(true,i,e,q);assert(p.all.state==NO_MATCH);
 puts("PASS: explicit A gate, match count, available distinct, denied init/query, truncated count, unrelated VID");
}
