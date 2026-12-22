/* SPDX-License-Identifier: GPL-2.0-only
 * One-slot decoded-frame handoff. Caller holds its own mutex. */
#ifndef VANILLA_LATEST_FRAME_H
#define VANILLA_LATEST_FRAME_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {AVFrame *slot; bool capture_valid; uint32_t capture_local_ms,replaced;} LatestFrame;
static inline void latest_clear(LatestFrame *m){av_frame_unref(m->slot);m->capture_valid=false;m->capture_local_ms=0;}
static inline void latest_offer(LatestFrame *m,AVFrame *owned,bool valid,uint32_t stamp){
 if(!owned||owned->width<=0)return;
 if(m->slot->width>0)m->replaced++;
 latest_clear(m);av_frame_move_ref(m->slot,owned);
 m->capture_valid=valid;m->capture_local_ms=stamp;
}
static inline bool latest_take(LatestFrame *m,AVFrame *dst,bool *valid,uint32_t *stamp){
 if(m->slot->width<=0)return false;
 av_frame_unref(dst);av_frame_move_ref(dst,m->slot);
 *valid=m->capture_valid;*stamp=m->capture_local_ms;
 m->capture_valid=false;m->capture_local_ms=0;return true;
}
#endif
