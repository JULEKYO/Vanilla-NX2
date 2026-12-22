# Build (Switch 2)

Original upstream Vanilla C sources based on commit `9f205694e2f940278ae335adb370c8b660aa7195`. Separate Wii-Sec-U server is GPL-3.0-or-later; this client independently implements its documented UDP wire protocol and does not include that project's GPL-3 source. This client is GPL-2.0-only (see LICENSE).

Use devkitPro devkitA64 + switch-portlibs (FFmpeg, dav1d, zlib, opusfile, opus, ogg, etc.) and ounce-devkit libounce. Verified build: devkitA64 GCC 15.2.0, libounce 20261127-1. Set DEVKITPRO and run `sh switch2/build.sh`. The NRO is at build-nx2/Vanilla-Switch2.nro. `icon.jpg` is a crop of this app's own UI render; font source and OFL in switch2/fonts.

Host tests, from the source directory (cc, pthread, Python 3; no console):

```
cc -std=gnu11 -O2 -pthread -Ilib switch2/test_bridge.c lib/vanilla.c lib/util.c lib/gamepad/*.c -lm -o test_bridge && ./test_bridge
cd switch2
cc -std=c11 -O2 -Wall -Wextra -Werror -DLAN_HOST_TEST lan_client.c test_lan_client.c -o test_lan_client
python3 test_peer.py
cc -std=c11 -O2 -Wall -Wextra -Werror direct_probe.c test_direct_probe.c -o test_direct_probe && ./test_direct_probe
cc -std=c11 -O2 ui.c preview_ui.c -lm -o preview_ui && ./preview_ui > home.ppm
```

Optional: run upstream Wii-Sec-U `wsu console-sim --size 160x90 --log-input` on the same host, then `./test_lan_client sim`; this checks direct UDP interoperability, including RAW RGB simulator video and neutral input on disconnect. `LAN_HOST_TEST` only allows loopback on a non-Switch host build. Switch build rejects public and loopback IPs.

No on-hardware Wii U or Switch 2 run was performed.

The public source build is silent by default. To enable music locally, provide an Ogg Opus file you have rights to use at switch2/menu.opus (48 kHz stereo recommended). Do not distribute that file with the code unless the rights permit it. The original private recording is not included.

System buttons: Home event API, experimental Switch 2 C-event command 171, session-scoped short HOME block, independent implementation using published protocol facts. No firmware changes. Source reference: https://github.com/XITRIX/borealis (library/include/borealis/platforms/switch/switch_chat_button.hpp). Long HOME remains the emergency system path. Test: cc -std=gnu11 -O2 -pthread -Iswitch2/system_buttons_mock switch2/system_buttons.c switch2/system_buttons_mock/test.c -o system_buttons-test && ./system_buttons-test.

## Analog menu navigation (v0.5)

Left stick or D-pad moves home focus. Analog navigation uses a 14,500
engage / 9,000 release hysteresis, dominant-axis lock, 350 ms first repeat,
and 125 ms sustained repeat. A neutral stick is required after opening or
returning to the menu. Raw gameplay stick values are unchanged. During
symbol pairing, left stick / D-pad selects the highlighted symbol and A
enters it. X, Y, and R still enter spade, diamond, and club directly;
the initial A focus is heart. Touch entry and B cancel remain intact.

Focused host test:
```
cc -std=c11 -O2 -Wall -Wextra -Werror switch2/menu_nav.c switch2/ui.c switch2/test_menu_nav.c -lm -o test_menu_nav && ./test_menu_nav
```

## LAN H264 extension (v0.6)

WSU1 wire format remains compatible. CONFIG codec 0 = JPEG, codec 1 = raw
RGB simulator, codec 2 = Annex-B H264. The video HELLO alone sets reserved
flags bit 0 to advertise support; older bridges/servers ignore it and
continue sending their existing codec. A compatible new sender MUST
negotiate this flag, send one complete low-latency access unit per frame
ID (monotonically increasing, no B-frame reordering), repeat SPS/PPS
before every IDR, and produce IDRs at least once per second. The existing
1200-byte fragmentation and maximum 768 fragments apply. Stream recovery
skips incomplete/malformed AUs and waits for SPS/PPS/IDR after a frame
gap or decoder failure, flushing at recovery. Decoder accepts up to
1280x720 coded pixels, and receives all references before presenting only
the newest decoded frame per receive batch. No firmware changes.

Actual host test (Linux FFmpeg with libx264):
```
cd switch2
cc -std=c11 -O2 -Wall -Wextra -Werror -DLAN_HOST_TEST lan_client.c test_h264_client.c -o test_h264_client
python3 test_h264_peer.py
```
Tests generate real x264 access units, simulate UDP packet reordering and
duplicates, initial predictive frames, frame loss, and decoder resync.
The resulting six recovered access units are independently decoded using
host FFmpeg. Existing JPEG transport test also remains valid.

## Independent LAN touch/controller polling (v0.7)

LAN and Cemu modes use a dedicated libnx thread to sample standard HID
state every ~4 ms and transmit at the existing 8 ms WSU1 interval (nominal
125 Hz). All socket/sequence operations on the input endpoint are
mutex-protected, disconnect stops the thread and releases input. If thread
creation fails the previous main-thread sending path remains active.
Video can block or drop without stopping ongoing input sampling. This is
not a firmware modification and does not increase hardware sample rate.
Physical Switch 2 timing remains unverified.

Focused host test simulates a 650 ms blocking video callback while an
independent input poller continues transmitting real UDP touch samples:
```
cd switch2
cc -std=c11 -O2 -Wall -Wextra -Werror -pthread -DLAN_HOST_TEST lan_client.c test_fast_input.c -o test_fast_input
python3 test_fast_input_peer.py
```

## SD settings and display filter (v0.8)

Configuration is independent of the NRO filename. The app saves the last
connection type, private server addresses separately per mode, region,
Sharp/Smooth display filter, and the supported upstream Vanilla Pipe's
local pairing tuple after a successful pairing. It does not store passwords
for Cemu/LAN, local Switch IP, Nintendo account information or native-direct
credentials. The legacy file `sdmc:/switch/vanilla-nx2.cfg` (VNX2/3/4) is
read and migrated to a dual-slot VNX5 journal (`.cfg.a`, `.cfg.b`), retaining
the older file as a recovery fallback. Atomic inactive-slot writes flush,
verify and use CRC32 plus generation numbers. A failed SD write leaves the
previous intact settings, retains current session state, and displays a
message in the menu. Never publish or share these SD configuration files:
the official upstream Pipe tuple contains its local GamePad PSK, and the
SD filesystem has no user access control. Delete the three config files
and their .tmp files to reset local settings.

The default display filter is **Sharp**, nearest-neighbor scaling
(`SWS_POINT`) without a post-processing pass. Select Filter: Smooth in
Settings to restore the previous fast bilinear filter. Both are saved.
This does not change the original source resolution or imply 720p is
faster; the normal 480p/60 stream remains supported.

Host test:
```
cc -std=c11 -O2 -Wall -Wextra -Werror -Ilib switch2/settings.c switch2/test_settings.c -o test_settings && ./test_settings
```

## Optional LAN stream statistics and H264 reordering (v0.9)

At the main menu, press ZL to toggle stream statistics for the next LAN/Cemu
session. Default OFF on every launch; no SD files, logs, network telemetry,
credentials or IPs are recorded. The small overlay shows received complete
access units, valid decoded frames and displayed frames per second, frame
gaps/missing IDs, incomplete assemblies, waiting-for-IDR drops, recoveries,
maximum decode/display time for the last window and most recent display
interval; for JPEG decode time includes display, whereas H264 defers display.
Values update at about one-second intervals while frames arrive.

H264 only: if a later complete access unit arrives before the expected one,
wait up to 8ms in the existing bounded three-slot reassembly buffer. In-order
AUs are delivered immediately. If the missing one arrives within that grace
window it is decoded in order; a genuine gap still triggers SPS/PPS/IDR
recovery. Host test:
```
cd switch2
cc -std=c11 -O2 -Wall -Wextra -Werror -pthread -DLAN_HOST_TEST lan_client.c test_h264_client.c -o test_h264_client
python3 test_h264_peer.py
python3 test_h264_peer.py reorder
```
The second test delivers twelve actual x264 AUs with cross-frame disorder and
verifies they are all received in order with zero gaps, then independently
decodes all 12 using host FFmpeg. First test preserves real packet-loss
recovery. Physical Switch 2 timing/stutter improvements remain unverified.

## v0.10: native gyro and accelerometer (Cemu)

Standard libounce HID SixAxisSensor APIs only. Cemu mode starts the current
handheld, Pro Controller, dual Joy-Con (right preferred, left fallback),
or single Joy-Con standard HID sensor; stops on focus loss/disconnect, and
re-selects on style changes. A real sample must be connected and have a
nonzero delta_time plus a changing sampling number; stale samples (>100 ms)
are invalid. Handheld and Joy-Con 2 availability/axis behavior still require
a physical Switch 2 test; no privileged HID activation or hidden services.

WSU1 input kind7 body remains 31 bytes; flags bit 0x02 and gyro offsets
25,27,29 are populated for valid motion. Additional optional kind13 is sent
only in Cemu mode, with 22-byte body `>BBQ6h` (big endian):
slot 0, flags 1=valid / 0=unavailable, timestamp in microseconds on the
Switch's monotonic clock, accel xyz signed int16 G*2048, gyro pitch/yaw/roll
signed int16 deg/s*16. Invalid reports have time/values zero and should not
be treated as a measured sample. Repeated polls retain the original
hardware sample timestamp; no motion sample is fabricated.

Original DSU protocol units: https://github.com/v1993/cemuhook-protocol
Native gyro rev/s: https://github.com/dekuNukem/Nintendo_Switch_Reverse_Engineering/blob/master/imu_sensor_notes.md
Frame conversion uses inverse of the documented DSU -> native Switch
mapping https://git.eden-emu.dev/Wick3dPhant0m/BananaNative/pulls/940 :
DSU accel = (HID.x,HID.z,-HID.y) in G; DSU gyro =
(HID.angular_velocity.x,-HID.angular_velocity.z,HID.angular_velocity.y)
*360 deg/s. Cemu must enable "Use motion" on DSUController.

Checks:
- Native libounce devkitA64 build with v0.9 telemetry + v0.10 motion module.
- `cc -std=c11 -O2 -Wall -Wextra -Werror switch2/motion_sensor.c switch2/test_motion.c -lm -o /tmp/test_motion && /tmp/test_motion`
- `cc -D__SWITCH__ -I switch2/motion_mock -I switch2 -std=c11 -O2 -Wall -Wextra -Werror switch2/motion_sensor.c switch2/motion_mock/test_motion_lifecycle.c -lm -o /tmp/test_motion_lifecycle && /tmp/test_motion_lifecycle`
- `python3 switch2/test_motion_wire.py` (launches actual C client against local UDP peer: legacy 31-byte payload, valid/invalid 22-byte motion extension).

## v0.11: opt-in freeze diagnosis
At Home press **ZL** to enable the statistics before Connect. In LAN/Cemu, samples update roughly once per second even when the stream stops supplying new video: the last decoder frame is retained by reference and repainted without counting that repaint as a genuine display frame. The "Stale" metric shows elapsed time since the last genuine presentation. The 1Hz local log at `sdmc:/switch/vanilla-stream-stats.txt` is overwritten on a new opted-in connection and stops at 64 KiB. It records only elapsed time, frame/packet rates, recovery/drop/error counts, latency and receive-buffer metrics; no IP, SSID, keys, or network logging. Default is off each launch. SD write failures do not stop streaming. Diagnostic repaint and local storage can add overhead when enabled; disable for normal play.
The requested receive buffer remains 512 KiB. The actual buffer (as reported by getsockopt), set/get errno, packet throughput, and stream receive errors are now measured. This build makes no claim to have fixed physical stuttering. Native build and host network/settings/menu regressions passed; independent on-device overlay/log behavior awaits a physical test.

## v0.12: minimal Home and contextual Setup
Home now has a mode selector, relevant Connect/Pair, Setup, Exit, and one status area. Setup is opened with X, A on Setup, or touch, and closed with B or Back. Direct mode remains diagnostics-only and shows region and radio status/explicit scan; Pipe shows region, server, Pair Wii U, filter and network diagnostics; LAN/Cemu show their own host IP, display filter, stream diagnostics and network diagnostics. ZL can still toggle LAN/Cemu diagnostics. All focus and touch targets share geometry, and menu music continues in Setup. Saved VNX5 configuration and transport are unchanged.

## v0.13 combined transport
Adds adaptive queued PCM audio with indexed packet extension (HELLO capability bit 0x02) and legacy PCM fallback, plus optional clock PONG (capability 0x04) for an estimated capture-to-display age, not physical glass-to-glass latency. The existing H264 flag remains bit 0x01. The earliest low-RTT monotonic offset is measured from an extended PONG echo + server time; old bridges returning 4-byte echo remain compatible, and unsupported clock metrics are absent. No server address, key, or wall clock is logged. Local UDP test with an artificial 1234567ms clock difference mapped a 15ms frame age with 2ms RTT. Audio jitter, H264 recovery/reorder, legacy JPEG/PCM, independent touch and motion tests passed. Physical performance still needs verification.
This internal build has direct mode-tile navigation: Cemu, Wii U LAN, Pair Wii U (native diagnostics-only), Vanilla Pipe, Exit; each mode opens its own page.

## v0.14 action-tile Home and adaptive receiver
The top-level menu now exposes only Pair, Connect, Setup and Exit. Each tile opens a distinct page. Pair chooses Direct radio (diagnostics only) or Vanilla Pipe, region, bridge address when needed, and the original four-symbol pairing flow for Pipe. Connect chooses Cemu, Wii U LAN, Pipe or Direct, shows the applicable address, and exposes Connect only for operationally supported transports. Setup exposes region, Sharp/Smooth filter, opt-in stream diagnostics and network diagnostics. Back returns home. Connecting and pairing completion/cancel return to their own page. Opening Pair does not overwrite the remembered Connect mode; VNX5 persistence is unchanged. Normal stream controls, gyro, audio and direct-radio limitations are retained.
The LAN receive loop yields 0.1ms after work and 1ms when idle (up to 256 datagrams/update, preserving fairness/bounds); no changes to menu or Pipe pacing. The same optional local metrics include poll rate, consumed UDP packets, receive-budget hits, audio jitter and estimated capture age. The clock estimate is not exact glass-to-glass latency. Native compilation and host regression tests passed (including 300 datagrams consumed as 256+44, complete H264 loss/reorder streams, legacy JPEG/PCM, audio queue, clock wire, touch 122.3Hz during deliberate video stall, settings, motion and contextual focus/touch). Physical Switch 2 performance, console audio and motion still need validation on this version.

## v0.15 original Home design restored
Original compact v0.11 visual layout is retained: connection mode selector, pairing/setup tile beside Connect, Exit and status. Unlike the older instruction-only Cemu/Wii U setup action, the setup/pair tile now opens contextual editable settings with Back. The remote host IP/address row is absent from Home and lives in Setup; Switch's own IP remains in the header for trusted-peer configuration. Region and pairing, filter and diagnostics remain available where relevant. Mode selection persists as before; X/Y opens Setup, ZL toggles opt-in stream diagnostics. The v0.14 action-tile experiment is superseded, but all indexed audio, clock metric, adaptive polling, motion, saved settings and H264 transport behavior are unchanged. Native build and all host protocol/UI regressions passed; no physical performance claim for this version.

## v0.16 diagnostic retention and stage timings
The v0.15 approved menu and protocol remain unchanged. With ZL stream diagnostics enabled, a WAIT-only or failed reconnect no longer opens/truncates the existing metrics log. After at least one genuine displayed frame and the next one-second sample, a staged header is verified and promoted to `sdmc:/switch/vanilla-stream-stats.txt`; the previous session is retained as `sdmc:/switch/vanilla-stream-stats-prev.txt`. Each is limited to 64 KiB. No log is created if diagnostics are disabled; no IP/address, SSID, pairing key or private payload is recorded. SD failure does not stop video. An interrupted rotation may leave the preceding session at the previous path. 
The local diagnostic log adds per-second fixed-memory approximate 0.5ms-bin averages/p95 for decoder and renderer total, scaler preparation/ref, framebufferBegin, swscale, HUD overlay and framebufferEnd, plus the time spent in the preceding stats snapshot/flush. Actual presentation and stale repaint counters remain separate. Snapshot/SD flush occurs before acquiring a framebuffer or during frame-independent idle update, not inside the measured display work. No rendering, queue, codec, resolution or transport behavior is changed. Native and host tests passed; the new physical stage measurements and retention are not yet verified on Switch 2.

### v0.17 experimental Cemu H264 receive/decode worker
Main thread owns framebuffer, UI and lifecycle. After successful config and
independent input creation, Cemu H264 uses an ordered receive/decoder worker,
one-slot decoded AVFrame handoff and a new-frame refresh after framebufferBegin.
Compressed references are not deliberately dropped. CONFIG changes return to
main by join, reconfigure and require fresh IDR. Stop joins before free.
Thread creation failure falls back to original synchronous path. Worker queries
allowed app cores, attempts documented alternate core and falls back default.
Stats add async_rx and decoded_replaced; hardware frame-rate/latency unverified.
Host mailbox ownership test: switch2/test_latest_frame.c (50,000 mock frames).

### v0.18 targeted audio DMA reserve (experimental)
Preserves v0.17 H264 receive/decode worker, v0.16 UI/gyro/clock diagnostics,
legacy WSU kind5 and negotiated indexed kind14 audio, and existing settings.
The old jitter logic allowed only two 256-frame DMA buffers despite target=6.
When both emptied, it rebuffered to target even with PCM waiting. This is now
an adaptive 2–5 DMA buffer ceiling (existing total indexed HW+SW cap stays six,
32 ms). Empty DMA with pending PCM refills immediately rather than forcing a
full second prebuffer. Missing indexed samples are concealed only when <=1 DMA
block remains. Single-release AudioOut fast path avoids unnecessary Contains
calls, and the per-receive path no longer reaps twice.

`audio_hw_empty_total` is appended to the stats columns (app-observed hardware
queue empty episodes, NOT measured silent duration); `audio_underrun_total` in
0.18 is specifically the subset when no software PCM also remained. Old stats
values are not directly comparable. Indexed audio missing/drop/reorder metrics
retain their meaning. No protocol or sender change required.

Host reproduction: simulated 48 kHz continuous source, service/arrival grouped
in 16 ms batches (3 blocks per batch), no transport losses, 6000 block periods.
Old implementation: 4000 played, 1989 empty post-startup periods, 1996 software
old-block drops, 1999 queue-empty observations. v0.18: 5998 played (startup
only), zero post-startup empty periods, zero drops, zero loss, zero starvation.
Both original jitter unit tests and new DMA reserve regression pass. Native
AArch64/libounce NRO compiles; physical performance remains unverified.

From switch2/:
  cc -std=c11 -O2 -Wall -Wextra -Werror test_audio_jitter.c -o /tmp/test_audio_jitter && /tmp/test_audio_jitter
  cc -std=c11 -O2 -Wall -Wextra -Werror test_audio_dma_reserve.c -o /tmp/test_audio_dma_reserve && /tmp/test_audio_dma_reserve

### v0.19 Cemu preconversion worker and Pipe lifecycle fix (experimental)
For Cemu H264 upscaling only, optionally use a third permitted application core distinct from the main and pinned RX core. The RX/decode worker produces a one-slot raw AVFrame mailbox; a scaler independently consumes its newest frame, calls the exact same libswscale flags (Sharp=SWS_POINT, Smooth=SWS_FAST_BILINEAR), and publishes one pooled 1280x720 RGBA frame. Main acquires the framebuffer and refreshes the newest converted reference, then copies exact visible RGBA bytes, draws HUD and submits. This moves the ~7ms measured v0.18 physical scale stage off the acquired framebuffer, but adds a bounded handoff; real latency and FPS must be measured, not assumed. No shader/quality/resolution change. Fallback to original v0.18 on native-size source, no distinct allowed core, affinity/thread/pool/scaler failure. Generation guard rejects a pre-reset frame; stop joins before freeing mailbox; no compressed reference drops. Existing Pipe and Wii U LAN paths never use this scaler.
Optional log appends async_scale (worker active), scaled_fps and worker_scale_avg/p95; existing scale stage measures copy rather than conversion when async_scale=1, and decoded_replaced now sums raw+converted mailbox replacements. Compare only similar actual hardware sessions and filter/encoder settings; estimated age is not physical glass-to-glass latency.
Pipe lifecycle patch serializes input lifecycle, clears stale state on restart and sends final best-effort neutral input before close. No native radio or protocol-authentication change.
Host validation: actual libswscale 854x480, 1280x720, 640x480 using both filters (all 921600 output pixels byte-identical to direct render); exact padded/tight row copies; ownership and generation guard; 50000 mailbox references; real Pipe pairing 5 cycles and connect/control/PCM/final neutral two reconnects; existing native build, VNX5, menu, diagnostics, 300-packet bounded receiver, clock, gyro, audio DMA reserve (5998 played, zero post-startup empty/drop/loss), MJPEG/PCM, true H264 loss/reorder (6/12 frames), 79 unique touch packets over 650ms (120.5Hz). Host timing is not Switch timing. Physical v0.19 not yet tested.

### v0.20 bounded audio reserve and fast re-prime
Merged onto v0.19 without changing scaler, setup, Cemu/pipe/lifecycle, gyro or
wire protocol. Audio still caps indexed total software+DMA at six 256-frame
blocks (32 ms), but allows all adaptive target blocks in DMA (max6 vs max5).
First connection keeps the startup reserve. After true DMA+software empty,
resume on two returning blocks rather than waiting up to all six, avoiding
an artificial additional full prefill. Reordering still waits on missing
predecessors; silence concealment only at <=1 DMA block remains.

New diagnostics columns appended after all v0.19 columns: maximum audio
callback interarrival gap (local monotonic clock), maximum audio pump gap,
maximum observed no-PCM/no-DMA episode and cumulative such episode duration
(ms). This is app-observed queue starvation/re-prime duration, not a physical
speaker measurement. Counters do not assume video decode or Wi-Fi is causal.
Raw v0.18 log showed ~901 receive updates/s, no stream-limit hits, no audio
reorder/late, persistent drops/underruns even in zero-missing seconds and no
material correlation with display_max/update_calls. Arrival/pump gap data
is needed before blaming the network or changing latency cap.

Host reproduction 6000 block periods, no transport loss, irregular 2/5/7 or
1/4/8-block arrival bursts: if worker also stalled until arrival, previous
empty periods 326/690 vs new 163/461, drops329/692 vs166/461. Continuous worker
polling between arrivals yields equal 163/461 empty periods in both versions
when arrivals exceed hard cap. No universal fix or physical improvement claim.
Regular stream under 3-block burst: no post-startup empty/drop/underrun. Host
unit test verifies two-block post-starvation re-prime, signed PCM, missing and
reorder, duration metrics, legacy and wrap; previous DMA stress test passes.

From switch2/:
  cc -std=c11 -O2 -Wall -Wextra -Werror test_audio_burst_jitter.c -o /tmp/test_audio_burst_jitter && /tmp/test_audio_burst_jitter

Public release validation: the silent source-only v0.20 build uses the same gameplay/streaming source as the private hardware-tested v0.20, with only optional menu music/linking and NACP label changed. The clean silent build was compiled, but the exact silent NRO has not been tested on hardware. The private v0.20 Cemu session was user-reported at roughly 61 FPS, usually below 45 ms estimated capture age, occasionally up to 49 ms; these observations are not guaranteed and do not measure glass-to-glass latency. See STATUS.md for scope.

## v0.20.1 player QoL (independent of direct-radio experiments)
Home retains the approved v0.20 pixels exactly. In a supported stream mode open Setup → Video & Audio. Press A or tap to cycle four filters: Sharp (existing nearest-neighbor), Smooth (existing fast bilinear), Bilinear, Bicubic. Auto FPS preserves v0.20 behavior; 30/60 are local display caps. Receiver, H264 reference decoding, input sampling and audio continue unrestricted; with asynchronous decoding, the one-slot mailbox keeps the newest frame while waiting, so the cap never queues old pictures. The PC/Wii U sender rate is not modified. Higher quality filters can require more work; actual Switch FPS/latency still requires hardware testing.
Game volume cycles 0% (mute)/25/50/75/100%. It scales signed PCM only before submitting game audio, with no change to default 100%, packet format, jitter policy or menu playback level. Local menu music may be disabled; source-only builds remain silent unless the user supplies an appropriately licensed optional Ogg Opus local file. Reset changes only video/audio preferences, never addresses, region, pairing or other connection settings. Diagnostics remains opt-in per app launch.
QoL options are stored separately in two checksummed generation slots `sdmc:/switch/vanilla-nx2-qol.cfg.a/.b` (16 bytes each, no addresses or credentials). The first run inherits existing VNX5 Sharp/Smooth without rewriting pairing; setting a new filter updates the nearest legacy Sharp/Smooth preference for rollback. VNX5 settings stay intact. If both QoL slots are corrupt, safe defaults are used and the app reports the problem. Failed writes leave the active slot and keep the new options for this session. Old versions ignore the new independent file.
Host tests: `cc -std=c11 -O2 -Wall -Wextra -Werror switch2/qol_settings.c switch2/test_qol.c -o /tmp/test_qol && /tmp/test_qol`, menu navigation and actual renderer/hit tests, 4 filters × 3 source sizes byte-identical direct vs staged output, previous settings and input/audio/transport regression suites. Public native NRO compiled with pinned devkitPro/libounce toolchain. Exact Home pixels compare against prior renderer. Physical v0.20.1 boot, FPS, audio and latency not verified.

## Main development changes after the v0.20.1 release

Holding D-pad directions now repeats at the same 350 ms / 125 ms menu timing as the stick. D-pad takes priority while held; a neutral input is required after opening or changing a modal. Raw gameplay controls are unchanged.

Pipe streaming drains only already-ready events (up to 32 or 8 ms per batch, whichever comes first), decodes all compressed references, and presents the newest decoded frame once per batch. There is no deliberate batching delay. Cemu's existing async receive and scale path is unchanged. The shared GamePad video parser validates actual UDP payload length, holds one bounded assembly independently of the receive ring, uses the first fragment's IDR flag, resets on reconnect, and preserves the existing 42,000-byte raw frame limit. This also applies to the experimental direct transport; it does not implement native radio pairing.

Additional host tests, run from this directory:
```
cc -std=c11 -O2 -Wall -Wextra -Werror switch2/test_pipe_batch.c -o /tmp/test_pipe_batch && /tmp/test_pipe_batch
cc -std=c11 -O2 -Wall -Wextra -Werror switch2/menu_nav.c switch2/ui.c switch2/test_menu_nav.c -lm -o /tmp/test_menu_nav && /tmp/test_menu_nav
cc -std=gnu11 -O2 -pthread -Ilib -Iswitch2 switch2/test_pipe_stream.c lib/vanilla.c lib/util.c lib/gamepad/*.c switch2/motion_sensor.c -lm -o /tmp/test_pipe_stream && /tmp/test_pipe_stream
```
The last test uses actual localhost UDP and synthetic GamePad envelopes, not real RF or a decodable picture. It verifies exact Annex B assembly, including sequence wrap/out-of-order fragments, truncated datagram rejection, reconnect/neutral input, maximum-size valid output, oversized assembly recovery, gyro and PCM. Native ARM64 compilation succeeded with the pinned SDK; the main changes after the release remain development code, not a new tested physical-console release. The released v0.20.1 artifacts are unchanged.
