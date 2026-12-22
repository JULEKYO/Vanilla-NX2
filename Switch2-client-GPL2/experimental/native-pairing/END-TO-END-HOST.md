# Synthetic direct GamePad end-to-end emulation (Linux test only)

**Not physical direct pairing.** This is a bounded test that integrates
existing verified protocol-engine fixtures and the existing mock transport.
The real WLAN backend, authenticated protected Wi-Fi association and native
route binding on Switch 2 remain missing. This does not enable Direct in
any NRO or claim playable physical Wii U emulation.

## Run the exact offline test

Use the already verified public pinned DRC-hostap source archive from
[OFFLINE-WPS.md](OFFLINE-WPS.md) and [OFFLINE-RSN.md](OFFLINE-RSN.md). Its
SHA-256 is `fee04ade6c77cf553ecd5e673fb666336f0af2227db858512c71aca83695333a`.
The build script verifies it, extracts it into a temporary directory, builds
unchanged WPS/RSN engine objects and two host-only fixture executables.

From `Switch2-client-GPL2`:

```
CHAIN=1 bash experimental/native-pairing/run-offline-rsn.sh /path/to/drc-hostap-a2f705d.tar.gz
CHAIN=1 SANITIZE=1 UBSAN_OPTIONS=halt_on_error=1 bash experimental/native-pairing/run-offline-rsn.sh /path/to/drc-hostap-a2f705d.tar.gz
```

No dependency archive or linked executable is distributed; licensing and
public pinned source references are in the two documents above. This
source-only test has no new production dependency. `CHAIN=1` is deliberately
an explicit Linux-only build option. The ordinary WPS/RSN fixtures and
standalone direct transport fixture retain their previous behavior without it.

## Chain, boundaries and observed result

1. A fixed synthetic user symbol selection and synthetic pairing advertisement
   initialize the transport-independent DRC model. Each mock session launches
   the separate credential/authentication fixture executable. Inside that
   child, a process-local seccomp filter makes network socket operations fatal.
   The unchanged pinned WPS protocol engines run full synthetic M1–M8+Done,
   validate the callback credential, then use that exact transient fixture key
   in the genuine RSN four-way state engine test (which checks DRC suite,
   matching pairwise TK, M3 group key delivery and AP/STA completion).
2. Only after both successful checks, the child emits a fixed 50-byte
   **test-only** record to an inherited anonymous FIFO. It is not a real
   credential envelope, signature or attestation protocol. It contains only
   the established synthetic known fixture identity, symbol selection and
   key, not anything supplied by a user or captured from a Wii U. No record
   is printed, written to disk or exported. The child checks the destination
   is a FIFO; the parent requires exact length, marker, candidate, symbols,
   test fixture key and successful child exit, and wipes the memory after
   use. Unexpected record contents or failed child results prevent handoff.
3. The parent then consumes that validated fixture credential in the existing
   `DrcPair` model. Only the **explicit simulated backend** supplies a fresh
   lease and generation; it does not pretend the child's result establishes a
   real protected association or route. Physical DRC addresses in the model
   remain logical test-only values. The existing transport uses the exact
   upstream five UDP port pairs on literal `127.0.0.1` only, with actual
   connected socket verification, not real DRC addresses. Socket descriptors
   are close-on-exec so the authentication child does not inherit them.
4. Actual GamePad packet engine checks: A press, signed motion fields,
   complete 512-byte test stereo PCM payload, benign command acknowledgement,
   exact reassembled synthetic IDR event bytes (SPS/PPS, slice header and
   fixture payload) and final neutral input packet before disconnect. The
   synthetic NAL payload validates byte assembly; it is **not decodable H264
   imagery**, video rendering or audible output. Two-phase key programming
   and real PHY/data-path behavior are not inferred from the test.
5. Wrong symbol and wrong RSN fixture PMK are independently rejected before
   any loopback endpoint can be opened. Invalid/cross-candidate/cross-symbol
   and changed fixture proof records reject and erase output. Wrong lease
   generation, changed BSSID, cancelled lease, expired report, incorrect
   destination socket, active link loss and immediate stop are independently
   checked with the preexisting lease gate. Lease releases once, reconnect
   uses a fresh mock generation. No Pipe command server datagrams are sent.
   The parent verifies loopback protocol flow across reconnect/stop; child
   fixtures are executed sequentially with strictly bounded message counts.

The Linux normal and ASAN/UBSAN (halt-on-error; cloud ptrace-based leak check
unavailable) runs passed. Ordinary Pipe CONNECT/motion/PCM/neutral stop and
five normal SYNC cycles passed. The Switch compile guard explicitly fails.
Separate verified portability fix: the inherited video slice writer used an
unaligned 32-bit store. Replacing it by a same-value big-endian `memcpy`
removes the UBSan report; old non-sanitized and new sanitized builds both
produced the exact expected entire synthetic NAL event. This does not change
the video format, decoder, UI or transport protocol.

**Completion criterion remains physical:** detect the user's Wii U SYNC
advertisement, perform authorized symbol pairing with the actual console,
establish real protected association through a supported Switch 2 WLAN
interface, then demonstrate real GamePad video/audio/controls and clean
reconnect. This test proves neither radio compatibility nor an actual factory
GamePad link. Do not remove the test guards, send this synthetic proof to a
real device, fabricate live backend verification, write firmware or guess
privileged service methods.
