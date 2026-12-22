# Vanilla NX2 USB read-only diagnostic (standalone experimental test)
Separate from the stable Vanilla NRO. No radio authentication, no networking,
no SD reads/writes by the app, no device claims/releases, interface selection,
USB resets, endpoint operations, transfers, firmware or system configuration.
A must be newly pressed after launch; B/+ exits. The documented SDK service
initialization binds only this process and obtains its state-change event;
the service session closes after the two descriptor queries.
The app uses only usbHsInitialize, usbHsQueryAllInterfaces,
usbHsQueryAvailableInterfaces and usbHsExit from exact pinned
libounce-20261127. It applies a VID-only filter for 0x0E8D, a MediaTek vendor
ID documented by the Linux mt76 driver. It shows the count of matching
interfaces (not unique devices), not raw VID/PID/device paths or descriptors.
No dump, log or identifiers other than the fixed VID constant.

All includes available plus acquired in the SDK description; it is not a
claim that another process's interface is available or usable. Available
means the service's reported unclaimed/available view. Permission denial,
restricted vendor filters, truncated results and absent matches cannot prove
that the chip does not exist. A matching external adapter can yield yes; a
match is not proof of internal WLAN, an accessible DRC interface, or native
pairing. USB host API cannot reveal a PCIe/SDIO/non-USB interface, and even USB
devices may be hidden or reserved by the platform. Hardware initialization is
unverified; the Toronja maintainer's physical kaiHEN setup reported usbHsInitialize
failure (0xf601), so a denial is entirely plausible. Do not retry repeatedly
if denied; exit and retain normal Vanilla installation.

Sources:
- https://github.com/switchbrew/libnx/blob/master/nx/include/switch/services/usbhs.h
- https://github.com/switchbrew/libnx/blob/master/nx/source/services/usbhs.c
  (same documented public wrapper in pinned libounce source)
- https://github.com/torvalds/linux/blob/master/drivers/net/wireless/mediatek/mt76/mt7925/usb.c
- https://github.com/Olmectron/toronja/blob/main/SWITCH2_HANDOFF.md

Build: DEVKITPRO pointing to pinned devkitPro/libounce-20261127, sh build.sh.
Native AArch64 link succeeded and NRO0 checked. Host model test:
cc -std=c11 -O2 -Wall -Wextra -Werror test.c -o /tmp/test-usb-probe
/tmp/test-usb-probe
Host tests verify explicit A gating, count/no-match/denied/truncation, not
physical radio or USB API behavior. This is a standalone diagnostic source, not a feature or binary of the
main release. Keep installed stable NRO untouched.

## Hardware observation

On one physical Switch 2, the tester reported `query unavailable/denied`
after pressing A. The UI combines initialization and query errors, so this
does not identify which call was denied or unavailable. It is not proof
that the radio is absent. No further USB test or interface acquisition was
attempted. Radio authentication is still unavailable through this method.
