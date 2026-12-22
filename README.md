# Vanilla-NX2
Wii u gamepad's emulator (vanilla) ported to the switch 2

Source-only project export (native client v0.20, final Windows Cemu bridge tests, Wii U LAN AudioFix). No Nintendo firmware, commercial art/audio, game assets, SDK binaries, Windows runtime, or saved personal settings are included. The menu is silent by default.

## Modes and verified scope

- **Cemu (Windows PC)**: Cemu displays the TV; Switch 2 displays its separate GamePad window and sends controller/touch/motion over the trusted LAN. Earlier real Switch 2 hardware testing confirmed live H.264 video, normal buttons, touch, gyro and Cemu process audio. A later private exact v0.20 Cemu hardware session was accepted by the user, who reported around 61 FPS, usually below 45 ms estimated capture age with an occasional 49 ms maximum. This is a user-reported session with no guaranteed FPS/latency; estimated age is not exact glass-to-glass latency. Cemu's VPAD implementation currently does not expose a HOME-button mapping; this is a Cemu-specific limitation despite WSU receiving HOME.
- **Public source v0.20**: retains the approved original Home design and contextual Setup, settings journal, Sharp/Smooth filter, adaptive receive polling, H.264 recovery/reorder and optional third-core preconversion, bounded PCM audio jitter buffering/fast re-prime, optional clock metric, independent controller sampling and motion. The public silent build is not identical to the private hardware-tested NRO only in local menu audio/build label; verified native compilation, not a new hardware test. See [STATUS.md](STATUS.md).
- **Wii U LAN (Aroma)**: direct local IP network between Switch 2 and a Wii U running the two Wii-Sec-U-based Aroma plugins. Native PowerPC plugin builds and host protocol tests were performed; a real Wii U run remains unverified. This does not promise operation without an original GamePad or replace the native GamePad radio.
- **Vanilla Pipe**: existing Linux Vanilla bridge mode. The upstream GamePad protocol is preserved; physical pairing is unverified.
- **Direct / native GamePad Wi-Fi**: diagnostics/experimental candidate scan only. Native direct authentication and pairing are NOT solved.

Use only your own trusted private LAN. Restrict exact peer IPs. Never forward UDP 4404, 4406 or DSU 26760 to the Internet. This project does not modify console firmware or NAND, and does not ship any exploits.

## Build from source

See [Switch 2 build instructions](Switch2-client-GPL2/BUILD.md) and [Wii U build instructions](WiiU-server-GPL3/docs/building.md).
Switch 2 uses the official devkitPro ARM64 toolchain/port libraries and ounce-devkit libounce; set DEVKITPRO and run `sh switch2/build.sh`.
Use a working homebrew environment you obtained independently. Optional local menu audio is a stereo 48 kHz Ogg Opus file you have rights to; without it, the menu builds silent.

Cemu bridge needs a Windows PC, Cemu, Python 3.13 x64, Pillow, windows-capture and PyAV 19.1.0 (libx264 available). Install these independently in a Python environment, then launch:
```powershell
python -m pip install Pillow windows-capture av==19.1.0
cd Cemu-bridge
$env:VANILLA_AUDIO="0"
python -B bridge_v19_fresh.py
```
For optional Cemu process audio, build the local WASAPI helper from [provided source](Cemu-bridge/audio-helper/README-PL.txt), place the resulting cemu-audio-loopback.exe beside the bridge and remove VANILLA_AUDIO or set it to 1. No helper binary is included. Only the exact Cemu process and its children are captured by the helper. In Cemu select a Wii U GamePad with the Vanilla profile, run one instance and open Separate GamePad view. Enter your own PC's actual IPv4 and exact trusted Switch IPv4 when prompted. The bridge uses DSU on loopback for local Cemu input.

## Tests and limitations

Host tests and commands are in Switch2-client-GPL2/BUILD.md: original Pipe workflow, JPEG/PCM transport, real x264 access units with UDP fragment loss/out-of-order and IDR recovery, independent input sampling (122.3Hz host with deliberate 650ms stall), analog/D-pad focus and touch hit-testing, settings migration/recovery, motion wire, clock synchronization, audio jitter and bounded receiver fairness (256+44 datagrams), Direct diagnostics and system button event mocks. Wii U upstream's 178 protocol checks passed previously. These tests do not establish console compatibility for every mode. Review any console homebrew before running it.

## Licenses and release checklist

See [LICENSE-NOTICES.md](LICENSE-NOTICES.md) and [RELEASE-CHECKLIST.md](RELEASE-CHECKLIST.md). GPL programs and their corresponding source are retained in separate directories; no proprietary audio or binaries are included. Independent Cemu bridge/helper code is source-available without an additional explicit license grant; see its SOURCE-AVAILABILITY.md. The project maintainer may choose an explicit license for those components later. Do not upload console SD settings files or logs: the optional local upstream Pipe pairing tuple contains device-local credentials.
