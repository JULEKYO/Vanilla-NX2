// SPDX-License-Identifier: GPL-2.0-only
#include "direct_probe.h"
#include <stdio.h>
#include <string.h>

#if defined(__SWITCH__)
#include <switch.h>
#endif

void direct_probe_classify(DirectProbe *probe)
{
    if (!probe) return;
    /* Upstream Vanilla RTL8720DF firmware serves 192.168.7.1/24.
     * Exclude network, bridge, and broadcast address. Do not equate subnet
     * membership with adapter identity or successful authentication. */
    probe->adapter_subnet = probe->connection_known && probe->ethernet &&
        probe->ip_known && probe->ipv4[0] == 192 &&
        probe->ipv4[1] == 168 && probe->ipv4[2] == 7 &&
        probe->ipv4[3] >= 2 && probe->ipv4[3] <= 254;
}
void direct_probe(DirectProbe *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->nifm_result = out->status_result = out->ip_result = out->wifi_result = out->scan_result = UINT32_MAX;
#if defined(__SWITCH__)
    Result result = nifmInitialize(NifmServiceType_User);
    out->nifm_result = result;
    if (R_FAILED(result)) return;
    out->nifm_available = true;
    bool enabled = false;
    result = nifmIsWirelessCommunicationEnabled(&enabled);
    out->wifi_result = result;
    out->wifi_known = R_SUCCEEDED(result);
    out->wifi_enabled = out->wifi_known && enabled;
    NifmInternetConnectionType type = 0;
    NifmInternetConnectionStatus status = 0;
    uint32_t strength = 0;
    result = nifmGetInternetConnectionStatus(&type, &strength, &status);
    out->status_result = result;
    if (R_SUCCEEDED(result)) {
        out->connection_known = true;
        out->connection_type = (uint8_t)type;
        out->connection_status = (uint8_t)status;
        out->ethernet = type == NifmInternetConnectionType_Ethernet;
        out->wifi_strength = strength > UINT8_MAX ? UINT8_MAX : (uint8_t)strength;
    }
    uint32_t ip = 0;
    result = nifmGetCurrentIpAddress(&ip);
    out->ip_result = result;
    if (R_SUCCEEDED(result) && ip != 0) {
        /* NIFM returns network-address bytes, same as struct in_addr. */
        memcpy(out->ipv4, &ip, sizeof(out->ipv4));
        out->ip_known = true;
    }
    nifmExit();
#endif
    direct_probe_classify(out);
}
void direct_probe_status(const DirectProbe *probe, char *out, size_t out_size)
{
    if (!out || !out_size) return;
    if (!probe) {
        snprintf(out, out_size, "Direct Wii U radio: not available in libounce.");
        return;
    }
    if (probe->scan_attempted) {
        if (probe->scan_timed_out) {
            snprintf(out, out_size, "Experimental scan timed out. No pairing attempted.");
        } else if (probe->scan_known) {
            if (probe->scan_candidates)
                snprintf(out, out_size, "Scan: %u Wii U name candidate(s)%s. Authentication unsupported.", (unsigned)probe->scan_candidates, probe->scan_truncated ? "+" : "");
            else
                snprintf(out, out_size, "Scan: no Wii U names found%s. Hidden networks may not appear.", probe->scan_truncated ? " in first 64 records" : "");
        } else {
            snprintf(out, out_size, "Experimental scan unavailable (0x%08x). No pairing attempted.", (unsigned)probe->scan_result);
        }
        return;
    }
    if (probe->adapter_subnet) {
        snprintf(out, out_size, "Direct radio unsupported. Wired 192.168.7.%u: possible USB Pipe, not verified.", (unsigned)probe->ipv4[3]);
        return;
    }
    if (!probe->nifm_available) {
        snprintf(out, out_size, "Direct radio unsupported. NIFM unavailable (0x%08x).", (unsigned)probe->nifm_result);
        return;
    }
    if (probe->wifi_known && !probe->wifi_enabled) {
        snprintf(out, out_size, "Wi-Fi is disabled. Direct radio still needs Wii U-specific authentication.");
        return;
    }
    if (probe->wifi_known && probe->wifi_enabled) {
        snprintf(out, out_size, "Wi-Fi enabled; direct radio blocked: Wii U-specific authentication not exposed.");
        return;
    }
    snprintf(out, out_size, "Direct radio unsupported. Wi-Fi status unavailable (0x%08x).", (unsigned)probe->wifi_result);
}

/* AccessPointDataOld is an opaque 0x34-byte record in SwIPC. We do not
 * guess offsets or expose other networks: search only for Wii U's known
 * SSID prefix and expected shapes within the record. A matching name is
 * merely a candidate (not the Wii U-specific WPS vendor IE). */
static bool ascii_hex(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}
static bool record_has_wiiu_candidate(const unsigned char *r)
{
    for (size_t i = 0; i + 16 <= DIRECT_PROBE_AP_RECORD_SIZE; i++) {
        if (memcmp(r + i, "WiiU", 4)) continue;
        size_t n = 4;
        while (n < 32 && i + n < DIRECT_PROBE_AP_RECORD_SIZE &&
               ascii_hex(r[i + n]))
            n++;
        /* Regular DRC SSID: WiiU + six MAC bytes encoded in hex. */
        if (n == 16 &&
            (i + n == DIRECT_PROBE_AP_RECORD_SIZE || r[i + n] == 0))
            return true;
        /* Pairing SSID: WiiU + hex middle + "_STA1"; upstream RTL
         * adapter matches this prefix/suffix instead of the vendor IE. */
        if (n > 4 && n + 5 <= 32 && i + n + 5 <= DIRECT_PROBE_AP_RECORD_SIZE &&
            !memcmp(r + i + n, "_STA1", 5))
            return true;
    }
    return false;
}
size_t direct_probe_count_candidates(const void *records, size_t byte_count, uint32_t record_count)
{
    if (!records) return 0;
    size_t max = byte_count / DIRECT_PROBE_AP_RECORD_SIZE;
    if (max > DIRECT_PROBE_MAX_AP_RECORDS) max = DIRECT_PROBE_MAX_AP_RECORDS;
    if (max > record_count) max = record_count;
    const unsigned char *r = records;
    size_t found = 0;
    for (size_t i = 0; i < max; i++)
        if (record_has_wiiu_candidate(r + i * DIRECT_PROBE_AP_RECORD_SIZE)) found++;
    return found;
}

void direct_probe_scan(DirectProbe *probe)
{
    if (!probe) return;
    direct_probe(probe);
    probe->scan_attempted = true;
    probe->scan_result = UINT32_MAX;
#if defined(__SWITCH__)
    if (!probe->nifm_available || (probe->wifi_known && !probe->wifi_enabled))
        return;

    Result rc = nifmInitialize(NifmServiceType_User);
    probe->scan_result = rc;
    if (R_FAILED(rc)) return;

    Service scan = {0};
    Service *general = nifmGetServiceSession_GeneralService();
    /* SwIPC / Switchbrew IGeneralService CreateScanRequest: command 2,
     * no input, one output domain object. Match libounce nifm.c pattern. */
    serviceAssumeDomain(general);
    rc = serviceDispatch(general, 2, .out_num_objects=1, .out_objects=&scan);
    if (R_FAILED(rc)) goto done;
    serviceAssumeDomain(&scan);
    rc = serviceDispatch(&scan, 0); /* IScanRequest::Submit */
    if (R_FAILED(rc)) goto done;
    uint64_t start = armGetSystemTick();
    uint8_t processing = 1u;
    do {
        rc = serviceDispatchOut(&scan, 1, processing); /* IsProcessing -> b8 */
        if (R_FAILED(rc)) goto done;
        if (!processing) break;
        if (armTicksToNs(armGetSystemTick() - start) >= 6000000000ULL) {
            probe->scan_timed_out = true;
            goto done;
        }
        svcSleepThread(50000000L);
    } while (1);
    rc = serviceDispatch(&scan, 2); /* GetResult: no output payload */
    if (R_FAILED(rc)) goto done;

    /* Only after explicitly requested scan, using documented old (cmd11)
     * return ABI: uint32 count and type-6 output buffer (map alias). It
     * remained named GetScanDataOld on later firmware. Current Switch 2
     * ABI not tested, so fail gracefully and don't try alternate IDs. */
    uint8_t records[DIRECT_PROBE_AP_RECORD_SIZE * DIRECT_PROBE_MAX_AP_RECORDS] = {0};
    uint32_t count = 0;
    serviceAssumeDomain(general);
    rc = serviceDispatchOut(general, 11, count,
        .buffer_attrs={SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
        .buffers={{records, sizeof(records)}});
    if (R_SUCCEEDED(rc)) {
        probe->scan_known = true;
        probe->scan_truncated = count > DIRECT_PROBE_MAX_AP_RECORDS;
        probe->scan_candidates = (uint32_t)direct_probe_count_candidates(records, sizeof(records), count);
    }
    memset(records, 0, sizeof(records));
done:
    probe->scan_result = rc;
    /* Close the temporary scan object even on timeout, no profile changes
     * or guessed Cancel command. Preserve current connection. */
    serviceClose(&scan);
    nifmExit();
#endif
}
