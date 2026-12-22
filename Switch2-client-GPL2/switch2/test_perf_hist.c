/* SPDX-License-Identifier: GPL-2.0-only */
#include "perf_hist.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 PerfHist h={0};assert(perf_hist_avg_ms(&h)==0&&perf_hist_p95_ms(&h)==0);
 for(unsigned i=0;i<95;i++)perf_hist_add(&h,1100);
 for(unsigned i=0;i<5;i++)perf_hist_add(&h,150000);
 assert(h.count==100&&h.sum_us==854500&&h.max_us==150000);
 assert(perf_hist_p95_ms(&h)==1.5);
 assert(perf_hist_avg_ms(&h)>8.54&&perf_hist_avg_ms(&h)<8.55);
 perf_hist_add(&h,100000);assert(perf_hist_p95_ms(&h)==150.0);
 perf_hist_reset(&h);perf_hist_add(&h,0);assert(h.count==1&&perf_hist_p95_ms(&h)==0);
 puts("PASS: fixed histogram, 95th percentile, overflow max and reset");
}
