#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Offline host-only build. No downloads or runtime connections.
set -euo pipefail
[[ $# == 1 ]] || { echo 'Usage: bash run-offline-wps.sh /path/to/drc-hostap-a2f705d.tar.gz' >&2; exit 2; }
root=$(cd "$(dirname "$0")" && pwd)
archive=$(realpath "$1")
expected=fee04ade6c77cf553ecd5e673fb666336f0af2227db858512c71aca83695333a
printf '%s  %s\n' "$expected" "$archive" | sha256sum -c -
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
# Only the exact pinned archive has been accepted above.
tar --extract --gzip --file "$archive" --directory "$work" --no-same-owner
h="$work/drc-hostap-a2f705daa143791180754100194c91714f7e8801"
flags=(-O2)
if [[ ${SANITIZE:-0} == 1 ]]; then
 flags=(-O1 -g -fsanitize=address,undefined)
fi
"${CC:-cc}" -std=gnu11 "${flags[@]}" -Wno-deprecated-declarations -ffunction-sections -fdata-sections \
 -DVANILLA_EXPERIMENTAL_WPS_HOST -DCONFIG_WPS -DCONFIG_TENDONIN \
 -I"$h/src" -I"$h/src/utils" -I"$root" \
 "$root/test_wps_offline.c" "$root/drc_pairing.c" \
 "$h"/src/wps/{wps,wps_common,wps_attr_parse,wps_attr_build,wps_attr_process,wps_dev_attr,wps_enrollee,wps_registrar}.c \
 "$h"/src/utils/{os_unix,common,uuid,eloop,wpa_debug,wpabuf,bitfield,base64}.c \
 "$h"/src/crypto/{crypto_openssl,random,dh_groups,sha256-kdf,sha256}.c \
 -Wl,--gc-sections -lcrypto -o "$work/test-wps-offline"
timeout 15 "$work/test-wps-offline"
