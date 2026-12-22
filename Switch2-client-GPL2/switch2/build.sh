#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
: "${DEVKITPRO:?set DEVKITPRO}"
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
O="$DEVKITPRO/libounce"; P="$DEVKITPRO/portlibs/switch"
mkdir -p build-nx2
arch="-mcpu=cortex-a78c+crypto -mtp=soft -fPIE"
music_def=""
if [ -f switch2/menu.opus ]; then
 aarch64-none-elf-gcc $arch -c switch2/menu_music_data.S -o build-nx2/menu_music_data.o
else
 music_def="-DVANILLA_NO_MENU_MUSIC"
 rm -f build-nx2/menu_music_data.o
fi
for f in switch2/main.c switch2/menu_nav.c switch2/settings.c switch2/qol_settings.c switch2/ui.c switch2/direct_probe.c switch2/lan_client.c switch2/motion_sensor.c switch2/menu_music.c switch2/system_buttons.c lib/vanilla.c lib/util.c lib/gamepad/*.c; do
 aarch64-none-elf-gcc $arch -std=gnu23 -O2 -g -D__SWITCH__ -D__SWITCH2__ $music_def -I"$O/include" -I"$P/include" -I"$P/include/opus" -Ilib -c "$f" -o "build-nx2/$(basename "$f" .c).o"
done
aarch64-none-elf-gcc $arch -specs="$O/switch.specs" -Wl,--gc-sections -o build-nx2/Vanilla-Switch2.elf build-nx2/*.o -L"$O/lib" -L"$P/lib" -lavcodec -lswscale -lswresample -ldav1d -lavutil -lopusfile -lopus -logg -lz -lm -lnx
nacptool --create "Vanilla (Switch 2)" "Vanilla contributors" "0.21-qol" build-nx2/Vanilla.nacp
elf2nro build-nx2/Vanilla-Switch2.elf build-nx2/Vanilla-Switch2.nro --nacp=build-nx2/Vanilla.nacp --icon=switch2/icon.jpg
