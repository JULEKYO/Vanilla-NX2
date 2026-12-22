/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VANILLA_SWITCH2_PIPE_BATCH_H
#define VANILLA_SWITCH2_PIPE_BATCH_H
#include <stdbool.h>
#include <stdint.h>
/* Drain only ready events; the caller neither waits for the budget nor drops
 * compressed reference events. Keep control/audio and menu responsive. */
enum { PIPE_EVENT_LIMIT=32, PIPE_DRAIN_BUDGET_US=8000 };
static inline bool pipe_batch_can_poll(unsigned count,bool streaming,uint64_t start,uint64_t now){
 return count<PIPE_EVENT_LIMIT&&(!streaming||!count||now-start<PIPE_DRAIN_BUDGET_US);
}
#endif
