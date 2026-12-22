# Offline DRC WPS protocol verification (host only)

This test is not a radio backend, not an NRO, not native Wii U pairing,
and not a claim that the Nintendo Switch 2 wireless service permits DRC.
It checks the actual upstream protocol engine with entirely synthetic,
in-memory peers and makes no live pairing attempt.

## Exact upstream source and licenses

Vanilla commit [9f205694e2f940278ae335adb370c8b660aa7195](https://github.com/vanilla-wiiu/vanilla/blob/9f205694e2f940278ae335adb370c8b660aa7195/pipe/linux/CMakeLists.txt)
pins [DRC-hostap a2f705daa143791180754100194c91714f7e8801](https://github.com/vanilla-wiiu/drc-hostap/tree/a2f705daa143791180754100194c91714f7e8801).
Its [conf/wpa_supplicant.config](https://github.com/vanilla-wiiu/drc-hostap/blob/a2f705daa143791180754100194c91714f7e8801/conf/wpa_supplicant.config)
selects WPS and `CONFIG_TENDONIN`, the upstream DRC-specific derivation path.
The fixture compiles the corresponding original `src/wps` protocol files,
normal OpenSSL cryptography, utility and entropy support. No change to
upstream code, derivation, authenticator checks, entropy, PIN validation
or encryption. This is the WPS message-level engine only, not the entire
Linux wpa_supplicant or EAPOL/802.11 transport.

DRC-hostap is BSD-licensed: see the exact pinned [README](https://github.com/vanilla-wiiu/drc-hostap/blob/a2f705daa143791180754100194c91714f7e8801/README)
and [COPYING](https://github.com/vanilla-wiiu/drc-hostap/blob/a2f705daa143791180754100194c91714f7e8801/COPYING).
The test-specific harness/script and existing pairing model are GPL-2.0-only;
OpenSSL 3.5.10 was the local host provider, whose source uses the
[Apache 2.0 license](https://github.com/openssl/openssl/blob/openssl-3.5.10/LICENSE.txt).
The test source does not vendor DRC-hostap/OpenSSL or distribute a linked
executable. The locally built test executable is for verification only,
not a binary release or a conclusion about combined redistribution rights.
No cryptographic library is added to the Switch NRO or release artifacts.

## Reproduction

The only required input is the public pinned source archive. Download it
separately, verify its SHA-256, then run offline on a Linux host with a C
compiler, standard development tools, OpenSSL development headers/libcrypto
and usable process-local seccomp support.

```
curl -fL https://codeload.github.com/vanilla-wiiu/drc-hostap/tar.gz/a2f705daa143791180754100194c91714f7e8801 -o drc-hostap-a2f705d.tar.gz
sha256sum drc-hostap-a2f705d.tar.gz
# fee04ade6c77cf553ecd5e673fb666336f0af2227db858512c71aca83695333a
bash experimental/native-pairing/run-offline-wps.sh drc-hostap-a2f705d.tar.gz
```

Run from `Switch2-client-GPL2`. The build script accepts only that exact
archive hash and makes no downloads. It extracts into a temporary directory,
compiles from upstream files without applying patches, runs with a 15-second
wall-clock bound, and deletes the build directory. Optional host sanitizers:

```
SANITIZE=1 bash experimental/native-pairing/run-offline-wps.sh drc-hostap-a2f705d.tar.gz
```

The fixture hard-errors for non-Linux or `__SWITCH__` compilation. At runtime,
it installs a process-local seccomp filter before running the peer state
machines; creating/connecting/listening on sockets and the tested network
syscalls are fatal. It uses no sockets (not even localhost), interface
selection, netlink, privileged service, external connection, raw RF,
credential files, user input, PIN iteration, or real Wii U identifiers.
The guard is for this fixed test only, not a generic sandbox for other
programs. Logs are suppressed and secret display is disabled; only a
fixed PASS line appears. No test binaries or session secrets are packaged.

## Observed result

- One synthetic user symbol selection through the existing `drc_pair_pin`
  model yields the expected fixture PIN. Both actual pinned WPS protocol
  roles run a single AP registrar/enrollee registration through M1–M8 and
  WSC Done (nine messages). The callback checks the exact fixture credential,
  synthetic peer identity, SSID, WPA2-PSK/AES and known 32-byte key. The
  registrar also confirms completion. Only then does the model accept
  credentials and advance to `DRC_WAIT_LINK`. It never reports LINK_READY.
- Three independent negative fixtures: one deliberately wrong synthetic PIN,
  truncation of M2 and one invalid M2 authenticator. Each is rejected with
  neither a credential callback nor registrar completion. Each run has
  at most twenty in-memory message operations; there is no retry or search.
- Normal Linux and address/undefined behavior sanitizer builds passed with
  the seccomp guard; leak detection was disabled only on the cloud executor
  because its ptrace restriction prevents leak-sanitizer operation.

This proves the unchanged DRC-hostap WPS message-level engine can be built
and exercised in isolation. It is not independent confirmation of physical
Wii U interoperability: both peers are the same upstream implementation.
EAPOL framing and the Wi-Fi association/authentication transport remain
unimplemented here. The next requirement is an authoritative supported
Switch 2 interface for authenticating a user-selected Wii U pairing session,
followed by verified interface-bound protected association and socket route.
Never treat synthetic WPS success as a live radio lease, weaken authentication,
or run this fixture against real hardware.
