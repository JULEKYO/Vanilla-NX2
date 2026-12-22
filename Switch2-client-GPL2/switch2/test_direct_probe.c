// SPDX-License-Identifier: GPL-2.0-only
#include "direct_probe.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    DirectProbe p;
    char status[256];
    direct_probe(&p);
    assert(!p.nifm_available && !p.ip_known && !p.adapter_subnet);
    direct_probe_status(&p, status, sizeof(status));
    assert(strstr(status, "unsupported") && strstr(status, "unavailable"));
    p.nifm_available = p.connection_known = p.ethernet = p.ip_known = true;
    memcpy(p.ipv4, (uint8_t[]){192,168,7,2}, 4);
    direct_probe_classify(&p);
    assert(p.adapter_subnet);
    direct_probe_status(&p, status, sizeof(status));
    assert(strstr(status, "possible USB Pipe") && strstr(status, "not verified"));
    p.ethernet = false;
    direct_probe_classify(&p);
    assert(!p.adapter_subnet);
    p.ethernet = true;
    for (unsigned i=0; i<256; i++) {
        p.ipv4[3]=(uint8_t)i;
        direct_probe_classify(&p);
        assert(p.adapter_subnet == (i>=2 && i<=254));
    }
    p.ipv4[2]=8;
    p.ipv4[3]=3;
    direct_probe_classify(&p);
    assert(!p.adapter_subnet);
    p.wifi_known = p.wifi_enabled = true;
    direct_probe_status(&p, status, sizeof(status));
    assert(strstr(status, "blocked") && strstr(status, "authentication"));
    p.wifi_enabled = false;
    direct_probe_status(&p, status, sizeof(status));
    assert(strstr(status, "disabled"));
    unsigned char records[DIRECT_PROBE_AP_RECORD_SIZE * 3] = {0};
    memcpy(records + 2, "WiiU123456abcdef", 16);
    memcpy(records + DIRECT_PROBE_AP_RECORD_SIZE + 9, "WiiU123456abcdef123456abcde_STA1", 32);
    memcpy(records + 2*DIRECT_PROBE_AP_RECORD_SIZE + 3, "WiiUNotAConsole", 15);
    assert(direct_probe_count_candidates(records, sizeof(records), 3) == 2);
    assert(direct_probe_count_candidates(records, DIRECT_PROBE_AP_RECORD_SIZE + 2, UINT32_MAX)==1);
    assert(direct_probe_count_candidates(NULL, sizeof(records), 3)==0);
    direct_probe_scan(&p);
    assert(p.scan_attempted && !p.scan_known && !p.scan_timed_out);
    p.scan_known = true; p.scan_candidates = 2;
    direct_probe_status(&p, status, sizeof(status));
    assert(strstr(status,"2 Wii U name") && strstr(status,"Authentication unsupported"));
    p.scan_timed_out = true;
    direct_probe_status(&p, status, sizeof(status));
    assert(strstr(status,"timed out") && strstr(status,"No pairing"));
    char tiny[2] = {'x','x'};
    direct_probe_status(&p, tiny, sizeof(tiny));
    assert(tiny[1] == '\0');
    direct_probe(NULL); direct_probe_classify(NULL); direct_probe_status(NULL, NULL, 0);
    puts("PASS: direct diagnostic status/guard tests (host model; not Switch2 radio)");
}
