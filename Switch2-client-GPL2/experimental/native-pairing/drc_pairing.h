/* SPDX-License-Identifier: GPL-2.0-only
 * Isolated transport-independent Wii U pairing model, no network/SDK calls.
 * Not enabled in v0.20 and not proof of actual console authentication. */
#ifndef VANILLA_DRC_PAIRING_H
#define VANILLA_DRC_PAIRING_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { DRC_CAP_5GHZ_RAW_IE=1u, DRC_CAP_VENDOR_WPS_PIN=2u,
 DRC_CAP_DRC_RSN=4u, DRC_CAP_BOUND_UDP=8u, DRC_CAP_ALL=15u };
typedef enum { DRC_IDLE,DRC_BLOCKED,DRC_WAIT_PIN,DRC_WAIT_CREDENTIAL,DRC_WAIT_LINK,
 DRC_LINK_READY,DRC_HANDOFF,DRC_FAILED,DRC_CANCELLED,DRC_TIMEOUT } DrcState;
typedef struct { uint8_t bssid[6]; unsigned frequency_mhz;
 const uint8_t *beacon_ies,*probe_ies; size_t beacon_len,probe_len; } DrcCandidate;
typedef struct { DrcState state; unsigned missing_capabilities;
 uint64_t deadline_ms,link_generation; uint8_t bssid[6],link_bssid[6],link_local[4],link_peer[4]; } DrcPair;
typedef struct { uint8_t bssid[6]; char pin[9]; } DrcWpsRequest;
typedef struct { uint8_t bssid[6],psk[32]; char ssid[17]; bool require_drc_protection; } DrcAssocRequest;
typedef struct { uint8_t bssid[6],local_ipv4[4],peer_ipv4[4];
 bool backend_auth_verified,backend_route_bound;
 uint64_t binding_generation,valid_until_ms; /* opaque lease ID, monotonic expiry */
} DrcLinkReport;
/* Candidate indication, not identity proof. */
bool drc_pairing_ie(const uint8_t *ies,size_t len);
bool drc_candidate(const DrcCandidate *c);
void drc_pair_init(DrcPair *p);
/* Explicit selected candidate only; model never sends a radio command. */
bool drc_pair_begin(DrcPair *p,unsigned caps,const DrcCandidate *selected,
 bool user_confirmed,uint64_t now_ms);
/* Explicit four symbols: 0 spade, 1 heart, 2 diamond, 3 club. Request output
 * is transient caller-owned memory; do not persist or log. */
bool drc_pair_pin(DrcPair *p,const uint8_t symbols[4],uint64_t now_ms,DrcWpsRequest *out);
/* Authenticated backend must supply exactly 32 byte PSK for selected BSSID.
 * This only constructs a future request; it never associates or saves keys. */
bool drc_pair_credentials(DrcPair *p,const uint8_t bssid[6],const uint8_t *psk,
 size_t psk_len,bool backend_wps_verified,uint64_t now_ms,DrcAssocRequest *out);
bool drc_pair_link(DrcPair *p,const DrcLinkReport *report,uint64_t now_ms);
/* One-time handoff to the same freshly inspected, unexpired lease. */
bool drc_pair_take_link(DrcPair *p,const DrcLinkReport *report,uint64_t now_ms);
void drc_pair_poll(DrcPair *p,uint64_t now_ms);
void drc_pair_cancel(DrcPair *p);
void drc_pair_fail(DrcPair *p);
void drc_wps_forget(DrcWpsRequest *r);
void drc_assoc_forget(DrcAssocRequest *r);
#endif
