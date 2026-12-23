# Vanilla-NX2

**Use your Nintendo Switch 2 as a Wii U GamePad.** Vanilla-NX2 is an unofficial port of [Vanilla](https://github.com/vanilla-wiiu/vanilla) with Cemu and experimental Wii U LAN support.

[**Download the latest release**](https://github.com/JULEKYO/Vanilla-NX2/releases/latest)

## In development: direct Wii U GamePad pairing (v0.21)

We are actively working toward native Switch 2 → Wii U GamePad pairing: press SYNC on the Wii U, enter the four symbols on Switch 2, and use it as a GamePad **without a PC, external adapter, or LAN plugin**. The first pairing-state and transport tests are implemented on the [v0.21 direct-pairing branch](https://github.com/JULEKYO/Vanilla-NX2/tree/v0.21-direct-pairing). The actual radio authentication remains in development and must be verified on hardware before it can be released.

## Get started

### Cemu on Windows

1. Download the Switch 2 NRO from [Releases](https://github.com/JULEKYO/Vanilla-NX2/releases/latest). Copy it to the `switch` folder on your SD card and open it from your existing homebrew menu.
2. On your PC, download the Windows Cemu bridge from Releases. Extract it and double-click `START-CEMU.cmd`; follow its first-time setup. In Cemu, use the provided GamePad controller profile and enable **Options → Separate GamePad view**.
3. Put your PC and Switch 2 on the same trusted Wi-Fi/LAN; choose **Cemu** on Switch 2, open **Setup**, enter your PC's local IP, then select **Connect**.

Your PC shows the TV screen and the Switch 2 shows the GamePad. The complete install ZIP and its instructions are available on the Releases page.

### Wii U (experimental)

Download the two Aroma plugins, `wsu-input.wps` and `wsu-stream.wps`, and follow the instructions in the Wii U deploy ZIP. Switch 2 and Wii U use the same local network; no PC is needed while playing. In the Aroma plugin settings, enable optional **Stream audio** and **Enable remote GamePad motion** only if wanted. Both are experimental and off by default. **Physical Wii U testing is still pending. Native direct GamePad pairing is not supported yet.**

## Features

- H.264 video at 854 × 480 with a target of 60 FPS in Cemu
- Buttons, analog sticks, touchscreen and motion controls in Cemu mode
- Audio in Cemu, improved buffered PCM in Vanilla Pipe, and optional Wii U LAN audio
- Four image filters (Sharp, Smooth, Bilinear, Bicubic) and Auto/30/60 FPS display cap
- Game volume, optional local menu music toggle and saved video/audio preferences
- Gyroscope and accelerometer transmission for Cemu, Pipe and Wii U LAN (the latter two need physical Wii U validation)
- Wii U-inspired interface with saved setup settings and optional diagnostics
- Separate Cemu, Wii U LAN and experimental Vanilla Pipe modes

## Performance and testing

| Measurement | Result |
| --- | --- |
| Displayed FPS, private v0.20 on physical Switch 2 | Approximately **61 FPS** |
| Estimated frame age, same physical session | Usually **under 45 ms**; occasional **49 ms** maximum observed |
| Source capture, final Windows host test | **60 FPS** |
| Final Windows local test receiver | **35 ms median**, 60 ms p95 estimated capture age |

The physical results are user-reported for one tested setup, not guaranteed performance or measured button-to-photon latency. The public v0.20.2 update compiles and passes host regression tests, but has not been separately tested on a physical Switch 2 or Wii U. It adds held D-pad navigation, more reliable Pipe frame assembly and presentation, and improved Cemu reconnect, idle efficiency and full-frame capture. Cemu currently has a limitation with the HOME button. See the detailed testing status for motion limitations. Direct pairing research continues separately on the v0.21 development branch.

## More information

- [Installation downloads](https://github.com/JULEKYO/Vanilla-NX2/releases/latest)
- [Detailed test status](STATUS.md)
- [Development and build instructions](DEVELOPMENT.md)
- [Licenses and attribution](LICENSE-NOTICES.md)

This is an unofficial homebrew project. No Nintendo ROMs, firmware, SDKs or commercial soundtrack are included. Use your own trusted private network; do not expose the streaming ports to the Internet.
