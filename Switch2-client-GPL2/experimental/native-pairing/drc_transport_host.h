/* SPDX-License-Identifier: GPL-2.0-only
 * HOST-ONLY verification of direct transport structure. Not a radio backend. */
#ifndef VANILLA_DRC_TRANSPORT_HOST_H
#define VANILLA_DRC_TRANSPORT_HOST_H
#if !defined(VANILLA_EXPERIMENTAL_DIRECT_HOST) || defined(__SWITCH__) || !defined(__linux__)
#error "Direct handoff lab is Linux localhost test only; never build for Switch"
#endif
#include "drc_pairing.h"
typedef struct {
 /* Backend reports a current lease. Must be non-blocking, generation unique
  * per authenticated link, invalidate immediately on route/peer change. */
 bool (*inspect)(void *ctx,DrcLinkReport *report);
 /* Transfer ownership of one connected UDP LOOPBACK descriptor, exact
  * local and peer ports. Returns -1 on failure. Never opens a real link. */
 int (*take_endpoint)(void *ctx,uint16_t local_port,uint16_t peer_port);
 /* Release owned backend lease once, after all packet listeners are joined. */
 void (*release)(void *ctx);
} DrcHostBackend;
uint64_t drc_host_monotonic_ms(void);
/* Consumes verified lease from model exactly once. Calls existing libvanilla
 * serialized session reservation. Stop using vanilla_stop(). */
int drc_transport_start_host(DrcPair *pair,const DrcHostBackend *backend,void *ctx);
#endif
