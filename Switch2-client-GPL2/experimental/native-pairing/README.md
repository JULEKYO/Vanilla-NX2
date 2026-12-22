# Native GamePad pairing lab (experimental, non-networked)

Base: published Vanilla NX2 v0.20 clean source
SHA-256 a58da1a5f4dba5486176eb11b9926a7460ba7740a3a02baf8a0ef39fd9e27271.
This directory is intentionally NOT called or compiled by the current NRO.
Its pairing model is pure C protocol parsing, request formatting and a
session state gate; it has no radio/backend implementation, IPC, sockets or
credential files. The separate HOST-ONLY direct-transport lab exercises the
real packet listeners over literal localhost sockets, never a real console.
See TRANSPORT-HOST.md. Neither is enabled in the existing NRO. No radio,
network profiles, firmware, kernel or NAND operation.

## What was implemented and verified

- A typed 5 GHz candidate requires the Wii U-specific vendor information
  element and an active selected PIN registrar. It parses complete beacon
  or probe-response IE lists, safely concatenates fragmented vendor IEs,
  rejects truncation, duplicate/ambiguous attributes, standard non-Wii-U WPS,
  pushbutton and inactive registrar. A matching advert is only a candidate:
  it is not cryptographic proof of a Wii U identity. No SSID-only inference.
- A session is blocked before accepting a PIN unless all four backend
  capabilities are verified and the user explicitly confirms one selected
  candidate. The model accepts four user-entered symbols (including leading
  zeroes) and formats the same request as upstream Vanilla. No generated
  alternatives, BSSID-derived PIN, automatic retries or transmission.
- One credential callback requires a verified successful WPS result,
  selected BSSID and exactly 32 nonzero key bytes. It constructs an ephemeral
  association request for upstream's BSSID-derived DRC SSID and explicitly
  requires DRC protection. No ordinary WPA fallback.
- Only a verified backend authenticated association to the selected BSSID
  AND a verified interface-bound route to the private DRC console address
  may transition to LINK_READY. Seeing a similar SSID, typing a PIN, receiving
  credentials, or obtaining a same-subnet address alone cannot do this.
  Link-ready here is a **model result**, not evidence of physical connection.
  A verified report has a nonzero backend lease generation and a monotonic
  expiry; the one-shot handoff requires the same fresh generation, BSSID,
  authenticated route and address tuple within 5 seconds (or lease expiry).
  Handoff wipes the retained temporary link identifiers.
- Monotonic timeouts: 60 seconds for explicit PIN entry, 60 for credential
  result, 15 for association. No implicit retries. Cancellation/failure
  clears session identity. PIN/PSK exist only in transient caller-owned
  request objects, with explicit wipe functions; caller must also wipe its
  original input buffers after use. This model never logs or persists them.

## Actual backend requirements (none verified on Switch 2 yet)

Capability mask must be derived from an implemented and verified backend,
not from UI choice, old scan result, or a guessed IPC ABI. Current public
libounce backend must supply zero capabilities and stay blocked.

1. DRC_CAP_5GHZ_RAW_IE: documented read-only typed BSS scan with frequency,
   selected BSSID and complete beacon/probe IE data. A 5 GHz radio and
   opaque SSID candidates are insufficient. Candidate matching is not
   identity authentication; require explicit user selection.
2. DRC_CAP_VENDOR_WPS_PIN: actual user-selected vendor-specific WPS
   enrolment, including credential success/failure, a bounded asynchronous
   wait and cancellation. The ordinary WPS checksum rules and vendor IE
   handling differ; a normal WPS PIN API would not automatically suffice.
   Return authenticated result and raw binary PSK; no saved profile.
3. DRC_CAP_DRC_RSN: complete authentic Wii U-specific protected association
   using the issued binary credential. Public Wi-Fi profile fields alone
   cannot implement the required custom authentication/key behavior.
   No weakening encryption, patched firmware, or guessed key APIs.
4. DRC_CAP_BOUND_UDP: verified private link and route to 192.168.1.10,
   bind gameplay sockets to that selected authenticated interface (not a
   similarly numbered home LAN). Handle cancellation and cleanup. Only then
   reuse libvanilla GamePad packet transport; the current local address
   flag still enters Pipe control handshake, so a supported direct-link
   handoff must be separately implemented. No fake success, no UDP sent
   by this lab.

## Evidence checked

Upstream Vanilla at
[9f205694e2f940278ae335adb370c8b660aa7195/pipe/linux/wpa.c](https://github.com/vanilla-wiiu/vanilla/blob/9f205694e2f940278ae335adb370c8b660aa7195/pipe/linux/wpa.c):
- create_connect_config (around line 1002) uses the BSSID-derived SSID,
  raw binary PSK represented as hex in its private configuration, RSN,
  and its custom association path.
- has_console_pairing_ie and is_console_pairing_bss (around 1050–1125):
  proprietary vendor type a4:c0:e1:f4 and selected PIN registrar. Both
  beacon/probe IE sets are considered, not just SSID.
- sync loop (around 1277–1392) uses the user-entered symbol PIN format,
  waits for WPS-CRED-RECEIVED then reads credential. Lab is an independent,
  bounded protocol extraction, not copying its privileged Linux calls.
- hostap reference [wps_is_selected_pin_registrar](https://w1.fi/hostapd/devel/wps_8c_source.html)
  verifies Selected Registrar active and rejects explicit pushbutton.
  Lab's stricter duplicate and malformed handling is intentional.
- [Vanilla connection documentation](https://github.com/vanilla-wiiu/vanilla/wiki/Connecting)
  and [Pipe](https://github.com/vanilla-wiiu/vanilla/wiki/Pipe) explain
  nonstandard authentication and why proprietary/full-MAC stacks cannot
  solve this by choosing a normal profile.

Current release SDK: libounce tag 20261127, exact commit
[00c83479fa023404d71736eaa9afe95fbfc303e8](https://github.com/ouncebrew/libounce/tree/00c83479fa023404d71736eaa9afe95fbfc303e8).
- nifm.h (125–145): NifmWirelessSettingData has SSID, passphrase and
  unknown fields, no documented custom vendor WPS or key derivation hook.
  Unknown fields are not safe to guess. SetNetworkProfile around 247–252
  is Admin-only; no profile writes attempted. Ordinary Request APIs only
  select a profile and grant network availability.
- wlaninf.c initialization refuses HOS >=15.0; obsolete wrapper is not
  a usable current Switch 2 scan/association backend.
- ldn.h 520–560 action-frame methods require LDN state; send requires
  LDN station/AP, action frames are not EAPOL or arbitrary protected
  data frames. No documented raw Ethernet/EAPOL transmit/receive API found.
- [Switch 1 Vanilla support](https://github.com/vanilla-wiiu/vanilla/issues/144)
  requires a modified Linux driver/firmware. That is not an NRO or a
  supported bare Switch 2 Horizon path. No speculative invocation.
- A separate external RTL8720DF Vanilla Pipe adapter and Wii U Aroma LAN
  plugins remain alternatives, not bare-console factory pairing.

## Christmas hardware evidence (only with user permission)

1. Establish whether the Wii U can reach its ordinary on-screen GamePad
   pairing screen and whether the existing app's documented NIFM status
   diagnostic reports Wi-Fi enabled/current connection type. Record only
   version, boolean/result codes, and whether the screen appeared. Do not
   share/capture the symbol PIN or saved keys, addresses or Nintendo IDs.
2. Before any new scan, verify a documented, current typed BSS API exists.
   Existing experimental legacy scan ABI is not verified on Switch 2;
   do not reinterpret opaque records or initiate new unverified calls.
   If a supported read-only IE scan becomes available, test while user
   explicitly selects their own Wii U pairing session, retain only the
   candidate count and typed-IE availability, not raw RF data or IDs.
3. Without authoritative support for capabilities 2 and 3, stop at
   diagnostics. A matching advert does not authorize or implement pairing.
4. If a future verified backend makes all capabilities available, integrate
   this lab into an opt-in experimental branch and ask for approval to
   perform one user's normal symbol-PIN pairing attempt. No brute force,
   firmware writes, security changes or privileged undocumented calls.
   Test cancellation, timeout, wrong peer, correct association and direct
   gameplay link before calling it working or publishing.

## Host deterministic tests

From this directory:
  cc -std=c11 -O2 -Wall -Wextra -Werror drc_pairing.c test_drc_pairing.c -o /tmp/drc-pair-test
  /tmp/drc-pair-test

  cc -std=c11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror drc_pairing.c test_drc_pairing.c -o /tmp/drc-pair-sanitize
  ASAN_OPTIONS=detect_leaks=0 /tmp/drc-pair-sanitize

Passed both on cloud host, including 20,000 deterministic malformed IE
inputs, all truncated prefixes of the valid fixture, multi-IE split,
explicit capability block, one-shot synthetic PIN, wrong BSSID/length/
unverified credential, wrong route/unverified association, timeouts,
cancel and transient-buffer clearing. LeakSanitizer disabled because
cloud executor ptrace is unsupported; model has no dynamic allocation.
No physical device or network was used.

For the isolated real pinned DRC-hostap WPS message-level verification, see [OFFLINE-WPS.md](OFFLINE-WPS.md). This is host-only and does not establish a native Wii U connection.

The next host-only test chains actual WPS credentials to the original protected RSN four-way state engines: [OFFLINE-RSN.md](OFFLINE-RSN.md).

## Hardware visibility check

See [USB read-only diagnostic](usb-readonly-probe/README.md): a standalone
public USB-HS query yielded an unavailable/denied result on one Switch 2.
It does not prove absence of internal hardware or provide a radio backend.

The complete synthetic offline-auth to loopback GamePad transport regression is in [END-TO-END-HOST.md](END-TO-END-HOST.md). This is not a physical direct connection.
