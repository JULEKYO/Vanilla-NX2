/* SPDX-License-Identifier: GPL-2.0-only */
#include "rgba_copy.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(void){
 const unsigned w=1280,h=720;size_t line=(size_t)w*4,stride=line+64;
 uint8_t *source=malloc(line*h),*dst=malloc(stride*h);assert(source&&dst);
 for(size_t i=0;i<line*h;i++)source[i]=(uint8_t)(i*13u+(i>>7));
 memset(dst,0x5a,stride*h);
 rgba_copy_rows(dst,stride,source,line,w,h);
 for(unsigned y=0;y<h;y++){assert(!memcmp(dst+y*stride,source+y*line,line));for(size_t x=line;x<stride;x++)assert(dst[y*stride+x]==0x5a);}
 rgba_copy_rows(dst,line,source,line,w,h);assert(!memcmp(dst,source,line*h));
 free(source);free(dst);puts("PASS: exact RGBA copy at tight and padded strides, row padding intact");
}
