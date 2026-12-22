# Offline WPS → protected RSN authentication test (host only)

This test chains the [offline WPS protocol fixture](OFFLINE-WPS.md) to the
unchanged DRC-hostap WPA2/RSN PSK authenticator and supplicant. It exercises
actual protocol state engines, not an 802.11 driver, radio association,
protected data transmission or a Switch 2 NRO. Both peers are synthetic
in-memory instances of the same upstream implementation.

## Reproduction and licenses

Exactly the same archive and dependency licensing as the WPS fixture:
Vanilla's [pinned build dependency](https://github.com/vanilla-wiiu/vanilla/blob/9f205694e2f940278ae335adb370c8b660aa7195/pipe/linux/CMakeLists.txt)
selects [DRC-hostap a2f705daa143791180754100194c91714f7e8801](https://github.com/vanilla-wiiu/drc-hostap/tree/a2f705daa143791180754100194c91714f7e8801)
with `CONFIG_TENDONIN`. The same checksum-pinned archive is supplied manually
and verified before extraction. No source patches, dev driver stubs or
cryptographic changes are applied to upstream. The test-specific C harness
uses public hostap state machine APIs and the existing synthetic WPS test;
its callback transport is a bounded array of in-memory messages, not sockets.
See upstream BSD [COPYING](https://github.com/vanilla-wiiu/drc-hostap/blob/a2f705daa143791180754100194c91714f7e8801/COPYING),
GPL-2.0-only fixture sources, and the OpenSSL 3.5.10 (Apache 2.0) host build
dependency as documented in OFFLINE-WPS.md. No linked test executable is
distributed, and no new dependency is added to the NRO. This is not a
combined binary redistribution or game hardware compatibility claim.

From `Switch2-client-GPL2`:

```
# Obtain the exact public upstream archive separately, per OFFLINE-WPS.md.
# SHA-256 fee04ade6c77cf553ecd5e673fb666336f0af2227db858512c71aca83695333a
bash experimental/native-pairing/run-offline-wps.sh /path/to/drc-hostap-a2f705d.tar.gz
bash experimental/native-pairing/run-offline-rsn.sh /path/to/drc-hostap-a2f705d.tar.gz
SANITIZE=1 bash experimental/native-pairing/run-offline-rsn.sh /path/to/drc-hostap-a2f705d.tar.gz
```

The Linux-only test scripts do not download data. The RSN script compiles
unmodified upstream AP/supplicant/common/WPS crypto and cache objects, the
GPL-2.0-only test harness, and a compile-time-only entrypoint in the WPS
fixture. That entrypoint makes one fixed synthetic user symbol selection and
returns the **actual authenticated credential callback** through a transient
memory buffer, not a file, log or actual Wii U credential. Standalone WPS
behavior remains unchanged unless the explicit `VANILLA_EXPERIMENTAL_WPS_EMBED`
macro is selected for this RSN test. Each test script uses a temporary build
folder removed on exit, a 15-second wall-clock timeout, and the test runs
under a process-local seccomp filter making network socket operations fatal.
The header guard refuses non-Linux or `__SWITCH__` compilation. No radio,
real association, network interface, privileged service, live credentials,
or actual remote console is accessed; the input is entirely fixed fixtures.

## Test observations

- Actual WPS registration M1–M8+Done validates synthetic user-selected PIN,
  both completion and credential callbacks, then passes that key in memory
  to the subsequent synthetic WPA2/RSN PSK peer state engines.
- Authenticator-generated and supplicant-generated RSN information elements
  use the upstream DRC-specific selectors (CCMP and PSK). The genuine upstream
  AP validator is supplied a synthetic 5180 MHz association context, validates
  the expected suite and rejects a separate non-DRC ordinary PSK selector.
  This is message/IE-level logic only: actual 802.11 management frames and
  EAPOL exchange on the radio remain unimplemented.
- The actual original state machines exchange four EAPOL-Key messages. In
  the correct-key case, the AP marks the peer authorized and the STA reaches
  `WPA_COMPLETED`. The two independent key-install callbacks supply equal
  pairwise temporal keys (including consistent multi-phase callback values).
  The STA's delivered group key equals the authenticator's own GTK snapshot
  at creation of M3. The AP mock group programming callback timing/index and
  later group rekeying are **not** verified: this test confirms M3 key delivery,
  not real driver group-key installation or protected data forwarding.
- The original pinned PTK function passes an independently computed, fixed
  synthetic KCK/KEK/TK reference. This checks exact fork-derived bytes, not
  merely agreement between the same two state engines. The reference was
  calculated offline with Python's standard HMAC-SHA1 against the fixed
  fixture and the published fork's key derivation; it uses no real key or
  nonce data and is not an independent hardware interoperability test.
- One deliberately wrong PMK, one truncated EAPOL M2, and one invalid M2 MIC
  all fail without AP authorization, STA completion or pairwise key installs.
  The separate ordinary AKM test rejects before a four-way exchange. No
  brute-force, automatic credential retries, modified protocol algorithm or
  weaker authentication option is implemented.
- The normal chained test and address/undefined behavior sanitizer run
  passed with the no-network syscall guard. The original standalone WPS
  regression also passed. Leak detection was disabled only in the cloud
  sanitizer run due to the unavailable ptrace capability.

**Remaining blocker:** the pure model stays at `DRC_WAIT_LINK` after synthetic
WPS completion (then the fixture cancels it). Real Switch 2 direct mode
must first obtain a documented authenticated radio association + protected
route from a suitable WLAN service, then use the existing lease/packet
handoff. Synthetic WPA2 state completion is never a live link-ready signal,
and neither test changes the production application, kernel, firmware, system
network settings or radio permissions. Same-library synthetic interoperability
and a key vector cannot prove physical Wii U interoperability.
