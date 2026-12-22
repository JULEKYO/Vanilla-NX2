// SPDX-License-Identifier: GPL-2.0-only
#ifndef VANILLA_SWITCH2_DIRECT_PROBE_H
#define VANILLA_SWITCH2_DIRECT_PROBE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    bool nifm_available;
    bool wifi_known, wifi_enabled;
    bool connection_known, ethernet;
    bool ip_known, adapter_subnet;
    bool scan_attempted, scan_known, scan_timed_out, scan_truncated;
    uint32_t nifm_result, status_result, ip_result, wifi_result;
    uint32_t scan_result, scan_candidates;
    uint8_t wifi_strength, connection_type, connection_status;
    uint8_t ipv4[4];
} DirectProbe;

/* Read-only NIFM inspection. Never associates, scans unrelated networks,
 * reads passwords, changes profiles, or writes system firmware. */
void direct_probe(DirectProbe *out);
/* Recompute adapter_subnet from read results; this is only an IP heuristic.
 * Exposed for deterministic host tests; does not perform IPC or network I/O. */
void direct_probe_classify(DirectProbe *probe);
/* Explicit experimental AP scan; never call automatically or while streaming.
 * Uses reverse-engineered legacy GetScanDataOld ABI, unverified on real Ounce.
 * Returns WiiU-shaped SSID candidates only; does not authenticate. */
void direct_probe_scan(DirectProbe *probe);
#define DIRECT_PROBE_AP_RECORD_SIZE 0x34u
#define DIRECT_PROBE_MAX_AP_RECORDS 64u
size_t direct_probe_count_candidates(const void *records, size_t byte_count, uint32_t record_count);
void direct_probe_status(const DirectProbe *probe, char *out, size_t out_size);
#endif
