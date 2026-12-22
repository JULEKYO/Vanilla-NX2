/* SPDX-License-Identifier: GPL-2.0-only
 * Fixed-memory per-second histogram for optional performance diagnostics. */
#ifndef VANILLA_PERF_HIST_H
#define VANILLA_PERF_HIST_H
#include <stdint.h>
#include <string.h>
#define PERF_HIST_BINS 128u
#define PERF_HIST_US 500u
typedef struct {
 uint32_t bins[PERF_HIST_BINS],count;
 uint64_t sum_us,max_us;
} PerfHist;
static inline void perf_hist_reset(PerfHist *h){memset(h,0,sizeof *h);}
static inline void perf_hist_add(PerfHist *h,uint64_t us){
 uint64_t i=us/PERF_HIST_US;
 if(i>=PERF_HIST_BINS)i=PERF_HIST_BINS-1;
 h->bins[i]++;h->count++;h->sum_us+=us;
 if(us>h->max_us)h->max_us=us;
}
static inline void perf_hist_merge(PerfHist *dst,const PerfHist *src){
 for(unsigned i=0;i<PERF_HIST_BINS;i++)dst->bins[i]+=src->bins[i];
 dst->count+=src->count;dst->sum_us+=src->sum_us;
 if(src->max_us>dst->max_us)dst->max_us=src->max_us;
}
static inline double perf_hist_avg_ms(const PerfHist *h){return h->count?(double)h->sum_us/(1000.0*h->count):0.0;}
/* 0.5ms upper-bound approximation. Last bin includes outliers; return
 * measured maximum for that bin rather than falsely reporting <=64ms. */
static inline double perf_hist_p95_ms(const PerfHist *h){
 if(!h->count)return 0.0;
 uint64_t target=((uint64_t)h->count*95u+99u)/100u,seen=0;
 for(unsigned i=0;i<PERF_HIST_BINS;i++){
  seen+=h->bins[i];
  if(seen>=target){
   uint64_t v=i==PERF_HIST_BINS-1?h->max_us:(uint64_t)(i+1)*PERF_HIST_US;
   if(v>h->max_us)v=h->max_us;
   return v/1000.0;
  }
 }
 return h->max_us/1000.0;
}
#endif
