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
of the v0.20.1 release.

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

## Switch 2 wireless chipset evidence (December 2026)

- [iFixit's Switch 2 board teardown, step 6](https://www.ifixit.com/Teardown/Nintendo+Switch+2+Chip+ID/188725) identifies the wireless component as MediaTek MT3681AEN. The [community hardware inventory at Switchbrew](https://switchbrew.org/w/index.php?mobileaction=toggle_view_mobile&title=Switch_2%3A_Hardware) associates it with MT7961 and similarity to MT7921LEN. This is useful identification evidence, not confirmation of interchangeable firmware, host interface, register map or driver ABI. The original Switch's Broadcom BCM4356-specific patch is not a suitable direct port to this hardware.
- The [Vanilla upstream compatibility list](https://github.com/vanilla-wiiu/vanilla/wiki/Wireless-Compatibility), updated December 7, 2026, reports MT7921 as working on Linux. That is evidence that a related chipset under a suitable software stack can support actual GamePad traffic; it does not demonstrate MT3681AEN compatibility or a usable Horizon application API. The same list distinguishes fully working devices from partial results and reports MT7922 as not working, so family membership alone is not sufficient.
- The [Linux Wireless mt76 documentation](https://wireless.docs.kernel.org/en/latest/en/users/drivers/mediatek.html) lists MT7921 implementations across PCIe, SDIO and USB on Linux. The kernel's [MT7921 Kconfig](https://github.com/torvalds/linux/blob/master/drivers/net/wireless/mediatek/mt76/mt7921/Kconfig) depends on MAC80211 for all three variants; the [USB implementation](https://github.com/torvalds/linux/blob/master/drivers/net/wireless/mediatek/mt76/mt7921/usb.c) likewise integrates with kernel MAC80211 operations. This is a kernel-managed radio stack, not a standalone user-mode library or a documented Switch 2 service ABI. Its availability does not establish a safe drop-in NRO backend.
- Therefore the next requirement remains a supported Switch 2 API with typed 5 GHz pairing advertisement data, authentic user-selected WPS enrolment, protected DRC association, and verified private-route socket binding. None of these missing operations can be inferred from chipset name or a generic kernel driver. Keep the host-only pairing/transport guard and stable diagnostics unchanged pending authoritative API evidence and a physical Wii U test; do not copy firmware, try unverified service commands or bypass the console's network security.

## USB and HID scope (public SDK evidence)

The latest published [libounce release, 20261127](https://github.com/ouncebrew/libounce/releases/tag/20261127) still exposes a conventional [USB host API](https://github.com/ouncebrew/libounce/blob/00c83479fa023404d71736eaa9afe95fbfc303e8/nx/include/switch/services/usbhs.h) for discovering/acquiring external USB device interfaces. Nothing in that documented API establishes access to the console's internal MediaTek wireless MAC or supports DRC authentication. The [HID API](https://github.com/ouncebrew/libounce/blob/00c83479fa023404d71736eaa9afe95fbfc303e8/nx/include/switch/services/hid.h) provides controller, touch and motion sampling, not an arbitrary Wi-Fi frame or protected WLAN association interface. A physical cable or HID path therefore cannot be assumed to turn into a Wii U factory GamePad link.

As additional compatibility evidence, the Toronja developer's [Switch 2 handoff notes](https://github.com/Olmectron/toronja/blob/main/SWITCH2_HANDOFF.md) report both USB device/host initialization failing in their actual kaiHEN setup (respectively `0x4bb25` and `0xf601`), and leave USB transfer unavailable there. This is one project/device report rather than a universal result for all firmware/loaders. Even working USB host support would describe external USB peripherals, not prove direct access to Switch 2's integrated radio. No USB/HID commands were issued by Vanilla NX2 during this source review, and no new hardware path is claimed.

## Current WLAN API research (December 22, 2026)

The published [libounce release list](https://github.com/ouncebrew/libounce/releases) still identifies 20261127 as latest. We also checked the repository's current default-branch [exported ABI](https://github.com/ouncebrew/libounce/blob/ce810490341568f10c9ee895c5d576b8ae6e5beb/nx/libounce.abi), [NIFM profile structure](https://github.com/ouncebrew/libounce/blob/ce810490341568f10c9ee895c5d576b8ae6e5beb/nx/include/switch/services/nifm.h), and [legacy WLAN wrapper](https://github.com/ouncebrew/libounce/blob/ce810490341568f10c9ee895c5d576b8ae6e5beb/nx/source/services/wlaninf.c). The exported WLAN wrapper is legacy-only and explicitly rejects system versions 15.0.0 and newer. It does not expose a documented current DRC association backend.

The community [WLAN service table](https://switchbrew.org/wiki/WLAN_services) lists three possible research areas: ordinary WLAN communication/frame APIs, private WLAN WPA command handling, and the WLAN network-driver service. Some method names and historical structure sizes are known, but their Switch 2 calling conventions, permitted operations, driver semantics, and ability to perform DRC-specific authentication are not established. The prior successful read-only service/firmware-version report proves that handles can be opened in one environment; it does not prove these lower-level operations are available. No unsupported calls were attempted. The separate USB visibility diagnostic returned unavailable/denied on one physical Switch 2, which also does not establish a WLAN backend.

The upstream [libounce issue list](https://github.com/ouncebrew/libounce/issues) currently contains no matching open WLAN-DRC request. The useful next research target is authoritative documentation or clarification from maintainers about typed scan information elements, user-authorized WPS/RSN operation, and a verified authenticated route. Do not infer an ABI or test unknown radio commands from a method name.
