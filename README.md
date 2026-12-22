# Vanilla-NX2

**Use your Nintendo Switch 2 as a Wii U GamePad.** Vanilla-NX2 is an unofficial port of [Vanilla](https://github.com/vanilla-wiiu/vanilla) with Cemu and experimental Wii U LAN support.

[**Download the latest release**](https://github.com/JULEKYO/Vanilla-NX2/releases/latest)

## Get started

### Cemu on Windows

1. Download [Vanilla-Switch2.nro](https://github.com/JULEKYO/Vanilla-NX2/releases/download/v0.20/Vanilla-Switch2.nro). Copy it to the `switch` folder on your SD card and open it from your existing homebrew menu.
2. On your PC, download the Windows Cemu bridge from Releases. Extract it and double-click `START-CEMU.cmd`; follow its first-time setup. In Cemu, use the provided GamePad controller profile and enable **Options → Separate GamePad view**.
3. Put your PC and Switch 2 on the same trusted Wi-Fi/LAN; choose **Cemu** on Switch 2, open **Setup**, enter your PC's local IP, then select **Connect**.

Your PC shows the TV screen and the Switch 2 shows the GamePad. The complete install ZIP and its instructions are available on the Releases page.

### Wii U (experimental)

Download the two Aroma plugins, `wsu-input.wps` and `wsu-stream.wps`, and follow the instructions in the Wii U deploy ZIP. Switch 2 and Wii U use the same local network; no PC is needed while playing. **Physical Wii U testing is still pending. Native direct GamePad pairing is not supported.**

## Features

- H.264 video at 854 × 480 with a target of 60 FPS in Cemu
- Buttons, analog sticks, touchscreen and motion controls in Cemu mode
- Cemu audio streaming and adjustable Sharp/Smooth video filters
- Wii U-inspired interface with saved setup settings and optional diagnostics
- Separate Cemu, Wii U LAN and experimental Vanilla Pipe modes

## Performance and testing

| Measurement | Result |
| --- | --- |
| Displayed FPS, private v0.20 on physical Switch 2 | Approximately **61 FPS** |
| Estimated frame age, same physical session | Usually **under 45 ms**; occasional **49 ms** maximum observed |
| Source capture, final Windows host test | **60 FPS** |
| Final Windows local test receiver | **35 ms median**, 60 ms p95 estimated capture age |

The physical results are user-reported for one tested setup, not guaranteed performance or measured button-to-photon latency. The public silent build compiled successfully but has not yet been separately tested on a physical Switch 2. Cemu currently has a limitation with the HOME button; gyro is not supported in Wii U LAN mode.

## More information

- [Installation downloads](https://github.com/JULEKYO/Vanilla-NX2/releases/latest)
- [Detailed test status](STATUS.md)
- [Development and build instructions](DEVELOPMENT.md)
- [Licenses and attribution](LICENSE-NOTICES.md)

This is an unofficial homebrew project. No Nintendo ROMs, firmware, SDKs or commercial soundtrack are included. Use your own trusted private network; do not expose the streaming ports to the Internet.
