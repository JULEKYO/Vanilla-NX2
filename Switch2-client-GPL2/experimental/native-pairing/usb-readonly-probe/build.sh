#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
set -eu
cd "$(dirname "$0")"
: "${DEVKITPRO:?set DEVKITPRO}"
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
O="$DEVKITPRO/libounce"
mkdir -p build
aarch64-none-elf-gcc -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -std=gnu23 -O2 -Wall -Wextra -Werror -D__SWITCH__ -D__SWITCH2__ -I"$O/include" -specs="$O/switch.specs" -Wl,--gc-sections,-Map,build/usb.map -o build/usb.elf main.c -L"$O/lib" -lm -lnx
nacptool --create "Vanilla USB Readonly Probe" "Vanilla contributors" "0.1" build/usb.nacp
elf2nro build/usb.elf build/Vanilla-USB-Readonly-Probe.nro --nacp=build/usb.nacp
