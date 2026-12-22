# Status, hardware and validation scope (v0.20)

**Cemu on Windows + physical Switch 2:** earlier physical sessions confirmed video, input, touch, audio and gyro. The user accepted the later private exact v0.20 pairing of native homebrew and final Cemu bridge with a report of approximately 61 FPS, usually below 45 ms estimated capture age, and an occasional maximum of 49 ms. This is a user observation from the tested configuration, not an independently calibrated guarantee. A target 60 FPS video pipeline is used. Network clock-estimated capture age is not exact glass-to-glass latency. Native Cemu HOME is limited by Cemu's VPAD mapping.

**Public source-only build:** the exact client source is retained except for silent-by-default optional local menu audio/build label; no private recording is distributed. Clean native NRO compilation passed for this source variant, but the resulting silent NRO has not been tested on a physical Switch 2. Source archive excludes binaries. The prior private NRO, logs and settings are not included.

**Wii U LAN (Aroma) AudioFix:** PowerPC/WUT/WUPS plugins compiled, 178 upstream protocol checks passed. Actual local simulator/receiver reconnects, controls, neutral release and BYE passed; indexed/legacy PCM and ring-buffer behavior tested as documented in WiiU-server-GPL3/BUILD-INFO.txt. Native physical Wii U/GX2/AX functionality not confirmed. Physical testing with a Wii U is still needed.

**Vanilla Pipe / native Wi-Fi:** Pipe protocol loopback pairing/neutral-release/reconnect and PCM tests passed. Direct Switch 2-to-Wii U GamePad Wi-Fi authentication and native pairing are not implemented or proven; Direct tile provides experimental diagnostics/scan only. Wii U LAN and Cemu are separate transports.

**Privacy:** opt-in local metrics record relative timing, frame/input/audio counters and socket buffer sizes; they are bounded and retain two sessions. Do not publish personal settings, saved upstream pairing tuples, SD logs, private media or device IPs. The repository ships no such data.
