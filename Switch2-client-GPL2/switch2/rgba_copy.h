/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VANILLA_RGBA_COPY_H
#define VANILLA_RGBA_COPY_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
/* Copy exact converted pixels, never resample or touch row padding. */
static inline void rgba_copy_rows(uint8_t *dst,size_t dst_stride,const uint8_t *src,size_t src_stride,unsigned w,unsigned h){
 size_t row=(size_t)w*4;
 if(dst_stride==row&&src_stride==row){memcpy(dst,src,row*h);return;}
 for(unsigned y=0;y<h;y++)memcpy(dst+(size_t)y*dst_stride,src+(size_t)y*src_stride,row);
}
#endif
