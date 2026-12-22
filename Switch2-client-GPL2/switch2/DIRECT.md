# Experimental direct radio investigation (Switch 2)

This is not a working direct GamePad emulator for an unmodified Wii U. It
provides a read-only NIFM status inspection and a separately user-selected,
experimental Wi-Fi candidate scan. Neither attempts Wii U authentication.

## Why ordinary Wi-Fi does not suffice

Nintendo confirms the Switch 2 supports 5 GHz and standard WPA-PSK, WPA2-PSK
and WPA3-SAE:
https://www.nintendo.com/en-gb/Support/Nintendo-Switch-2/Nintendo-Switch-2-Internet-Connection-FAQ-2879083.html

Vanilla's own Wii U connection documentation:
https://github.com/vanilla-wiiu/vanilla/wiki/Connecting
https://github.com/vanilla-wiiu/vanilla/wiki/Wireless-Compatibility
https://github.com/vanilla-wiiu/vanilla/wiki/Pipe

The Wii U uses a proprietary variant of WPS and WPA2 (vendor-specific
information/cipher identification, plus modified/rotated key derivation).
The Linux implementation needs a modified supplicant; certain FullMAC radios
also require a compatible firmware patch. The old Switch 1 Linux route is
not an NRO on Switch 2 Horizon.

The native client already contains the UDP GamePad protocol. The missing
step is the radio association/authentication, not the UDP transport. Upstream
Vanilla commit 9f205694e2f940278ae335adb370c8b660aa7195:
https://github.com/vanilla-wiiu/vanilla/blob/9f205694e2f940278ae335adb370c8b660aa7195/pipe/linux/wpa.c
The Wii U uses 192.168.1.10 on its private GamePad link; the stock libvanilla
local backend still requires Vanilla Pipe even with its local address flag.
An NRO cannot simply call vanilla_start(LOCAL) to skip authentication.

## Public services checked

Libounce source commit ce810490341568f10c9ee895c5d576b8ae6e5beb:
https://github.com/ouncebrew/libounce/blob/ce810490341568f10c9ee895c5d576b8ae6e5beb/nx/include/switch/services/nifm.h
https://github.com/ouncebrew/libounce/blob/ce810490341568f10c9ee895c5d576b8ae6e5beb/nx/source/services/wlaninf.c
NIFM only exposes standard profile/status APIs. The old wlan:inf wrapper
explicitly rejects firmware >=15.0.0. There are no public libounce wrappers
which accept a custom WPA/WPS handshake, custom key derivation, or raw data
frames. LDN action frames are not equivalent to unrestricted 802.11 data
frames or EAPOL and do not implement DRC authentication.

Switchbrew's reverse-engineered original Switch WLAN service table:
https://switchbrew.org/wiki/WLAN_services
The old wlan:inf and wlan:lcl services disappeared with 15.0.0. Modern
wlan:p is private and no public retail access was documented. No working
Ounce raw-radio API was found.

## v0.21: native pairing development status

The v0.21 target is normal Wii U SYNC pairing on the Switch 2, using the
four symbols shown by the Wii U, followed by reconnecting without a PC or
additional radio hardware. This remains a development target, not a feature
of the v0.20 release.

On a physical Switch 2, separate read-only diagnostics successfully opened
the network and WLAN service handles and retrieved WLAN firmware-version
metadata. That establishes service access only. It does not show that the
service accepts a custom authentication method, arbitrary radio frames, or
the protected DRC data path. No native association with a Wii U was
attempted or demonstrated.

The radio backend, credential handling, actual connection and reconnection
must be tested independently before enabling the Direct connection mode.
Acceptance criteria:

- Discover a Wii U actively offering GamePad pairing (not merely a matching
  network name).
- Enter the four SYNC symbols, complete the Wii U's authenticated pairing
  flow, and establish the private GamePad link.
- Receive video and audio, transmit controls including touch and motion,
  and reconnect using saved pairing data without another device.
- Repeat on physical hardware, including cancelling a failed connection,
  restoring ordinary network operation, and retaining the existing
  Cemu/Pipe/LAN modes.

## Status and experimental scan

`direct_probe()` uses only public NIFM reads: Wi-Fi enabled, network type and
status, current private address. It doesn't request a profile or read any
passwords. It never writes the NAND, installs services, changes Wi-Fi
settings or starts pairing.

`direct_probe_scan()` is a separate, *explicit* experiment, not to be called
at startup/in the background or while playing. It opens the NIFM scan request
using command 2, submits with 0, polls 1 for at most 6 seconds, checks 2,
then attempts the documented legacy command 11 with bounded output. The
request object is always closed. The original Switch IPC signatures:
https://switchbrew.org/wiki/Network_Interface_services
https://reswitched.github.io/SwIPC/ifaces.html
https://reswitched.github.io/SwIPC/types.html
These identify AccessPointDataOld as 0x34-byte opaque entries. We only search
them for a known WiiU SSID byte pattern, without guessing field offsets.
No unrelated names, MAC addresses, credentials or scan dumps are stored.
No association/authentication is attempted. A found name is not proof of
an authentic Wii U, and a hidden or filtered Wii U can be missed. The ABI
works by specification on older Switch; the current Switch 2 return behavior
is unverified. Failure is reported explicitly with a Result code.

A normal scan can briefly interrupt Wi-Fi activity because the radio visits
other channels, so only start it at the explicit user action in Direct mode.

## Actual PC-less accessory alternative

Upstream Vanilla has embedded firmware for a separate RTL8720DF board
(note the DF variant, not DN):
https://github.com/vanilla-wiiu/vanilla/tree/9f205694e2f940278ae335adb370c8b660aa7195/pipe/rtl8720df
The upstream firmware emulates an ASIX AX88772 USB Ethernet adapter,
provides DHCP 192.168.7.0/24 and runs the normal Vanilla Pipe protocol at
192.168.7.1:51000. Its protocol header SHA256:
e05a908b406adbdd92131300d131c1b4a19af3db7b32e7515d8a1c18a3d1a037
This is exactly the same header as the original Switch 2 client.

The original Switch Ethernet service documentation includes the AX88772:
https://switchbrew.org/wiki/Ethernet_services
But this does not establish support on Switch 2. The board requires hardware
assembly/programming before use. No custom firmware was flashed or written
to any device during this project. Even if it works, it is an external
small-hardware bridge, not direct radio pairing between bare consoles.

## Tests

- Native source cross-compiled against the selected libounce SDK using
  devkitA64 Cortex-A78C with -D__SWITCH__ -D__SWITCH2__, -Wall -Wextra -Werror.
- Host deterministic tests cover absent service, disabled Wi-Fi, wired
  subnet boundaries, opaque-record scan matching, count limits, timeout/error
  messaging, and NUL termination of short output buffers.
- A physical Switch 2 was used for separate read-only service diagnostics.
  The scan, native Wii U authentication, and USB accessory have not been
  verified with real Wii U hardware.
