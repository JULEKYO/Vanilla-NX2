# Direct authenticated-lease handoff (HOST-ONLY packet engine test)

This builds on the pure pairing model added on branch v0.21-direct-pairing
(commit 55d96b2). The v0.20.1 maintenance merge retains stable transport/UI behavior. This is a Linux localhost test, **not an NRO**, not a
native radio implementation and not a working physical direct connection.
It must not be enabled on Switch (the header errors out there).

## What the actual existing packet engine requires

In upstream libvanilla gamepad.c, connect_as_gamepad_internal first connects
to the Pipe command server on 51000/51100. Only after receiving its CONNECTED
control code does it open/drop five UDP endpoints and start the regular
listen_video, listen_audio, listen_input and listen_command threads.
The VANILLA_ADDRESS_LOCAL flag changes address selection, not that control
plane. Thus never set that flag to pretend that radio pairing already works.

The five port pairs (client/console) are upstream protocol constants:

- messages 50110/50010
- video 50120/50020
- audio 50121/50021
- input 50122/50022
- commands 50123/50023

The direct lab uses the very same packet listeners and serialized libvanilla
event-loop lifecycle after consuming a short-lived, authenticated backend
lease. No Pipe control socket, SYNC, CONNECT or UNBIND is involved.

## Ownership and fail-closed behavior

- DrcPair LINK_READY now retains temporary identity, address tuple and opaque
  nonzero backend lease generation, only until a one-shot handoff, expiry,
  failure or cancel. It accepts a fresh inspected report for that same
  generation, BSSID and private interface-bound route. Maximum handoff age
  5 seconds or earlier lease expiry. No user PIN/PSK retained. A caller
  must not make up the backend report/generation; the model has no native
  backend, so this is a synthetic host test only.
- drc_transport_start_host requires the one-shot ticket. It can fail prior to
  consuming it. Ownership transfers only after successful model consumption;
  after that, its release callback runs exactly once, including reservation,
  allocation, startup, descriptor, listener, expiry, link loss and stop
  failures. The callback must not close descriptors already transferred.
- The mock descriptor provider returns connected IPv4 SOCK_DGRAM descriptors
  with fixed local/remote ports; the test runner verifies getsockname,
  getpeername, socket type and literal 127.0.0.1 addresses. Any incorrect
  port, duplicate descriptor, invalid socket or non-loopback address fails
  before listeners start. It never opens a physical interface, sends to
  192.168.1.10 or permits arbitrary destinations. The authenticated DRC
  identity and address tuple are separately synthetic logical metadata.
- With VANILLA_EXPERIMENTAL_DIRECT_HOST on Linux ONLY, a guarded internal
  mode in gamepad.c sends via connected UDP descriptors, not global
  SERVER_ADDRESS or sendto address rewriting. No macro in the current
  NRO build. No changes to normal legacy Pipe sendto under normal build.
- The existing event loop / worker threads use the same video, audio,
  command and HID code. Connected event means mock sockets/listeners
  launched, not console connection. A host-specific latching fix avoids
  starter deadlock if a test lease fails before the event waiter wakes.
- Backend report is rechecked before each descriptor, before starting
  listeners, and each 25 ms while active, with monotonic lease expiry.
  Loss/expiry triggers interruption and bounded socket timeout (250 ms);
  join before descriptors close or lease release. Existing input thread
  attempts a final best-effort neutral release. Any future production
  backend must additionally enforce immediate route revocation at socket
  level; polling is not a security guarantee for live hardware.
- Main/direct UI must never infer success from return code (which only means
  async session launched). The lab emits the existing CONNECTED event only
  after exact sockets and listeners are ready. Failed startup ends the
  event loop without claiming connected. Explicit vanilla_stop remains
  join/cancel path. No speculative state or system-profile changes.

## Verified host tests

From Switch2-client-GPL2:
  cc -std=gnu11 -O2 -pthread -DVANILLA_EXPERIMENTAL_DIRECT_HOST -Ilib \
    experimental/native-pairing/drc_pairing.c \
    experimental/native-pairing/drc_transport_host.c \
    experimental/native-pairing/test_drc_transport_host.c \
    lib/vanilla.c lib/util.c lib/gamepad/*.c -lm -o /tmp/drc-transport-test
  timeout 15 /tmp/drc-transport-test

This runs an authenticated logical lease with a local fake peer:
- Wrong generation, changed BSSID, cancelled and expired lease before handoff: zero descriptors opened.
- Wrong UDP peer port: descriptor rejected and lease released.
- Five valid connected endpoints, actual HID A press and distinct signed
  six-axis motion bytes from the stable atomic motion API, final neutral
  stop bytes; actual existing PCM packet→audio event; benign unknown
  command→actual command ACK; one synthetic IDR envelope→video event.
  Synthetic payload is not a decodable picture, no actual video test.
- One-shot handoff rejects repeated call. Reconnect works.
- Lease loss, expiry and immediate stop free the worker and release exactly once.
- A bound local Pipe server received zero datagrams through all direct
  operations. No actual 192.168.1.10 traffic, network other than localhost,
  real pairing secrets, credentials or physical devices.
- The source fails compilation when __SWITCH__ is defined.

Existing Pipe host regressions remain separate and run without the experimental
macro. This tests source behavior, not physical hardware.

## Remaining work

All four missing real backend operations from README.md still block
physical pairing; no public SDK implementation of them has been found.
The production direct adaptor must obtain a verified authenticated and
interface-bound lease from an authoritative radio API, own a close/cancel
interface and bind validated sockets to that selected route. Do not remove
the host compile guard until that is verified, create a fake success mode,
or replace real authentication with a local IP check.

The shared GamePad command/video parsers are inherited, not newly security-
audited. A production backend must enforce authenticated peer+port filtering
and separately validate/fuzz packet lengths before enabling on hardware.
