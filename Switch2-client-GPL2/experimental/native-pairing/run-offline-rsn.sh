#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Offline host-only build. No downloads or runtime connections.
set -euo pipefail
[[ $# == 1 ]] || { echo 'Usage: bash run-offline-rsn.sh /path/to/drc-hostap-a2f705d.tar.gz' >&2; exit 2; }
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
chain_flags=()
if [[ ${CHAIN:-0} == 1 ]]; then chain_flags=(-DVANILLA_EXPERIMENTAL_CHAIN_HOST); fi
if [[ ${SANITIZE:-0} == 1 ]]; then
 flags=(-O1 -g -fsanitize=address,undefined)
fi
"${CC:-cc}" -std=gnu11 -D_GNU_SOURCE "${flags[@]}" "${chain_flags[@]}" -Wno-deprecated-declarations -ffunction-sections -fdata-sections \
 -DVANILLA_EXPERIMENTAL_RSN_HOST -DVANILLA_EXPERIMENTAL_WPS_HOST -DVANILLA_EXPERIMENTAL_WPS_EMBED \
 -DCONFIG_WPS -DCONFIG_TENDONIN -I"$h/src" -I"$h/src/utils" -I"$root" \
 "$root/test_rsn_offline.c" "$root/test_wps_offline.c" "$root/drc_pairing.c" \
 "$h"/src/ap/{wpa_auth,wpa_auth_ie,pmksa_cache_auth}.c \
 "$h"/src/rsn_supp/{wpa,wpa_ie,pmksa_cache}.c \
 "$h"/src/wps/{wps,wps_common,wps_attr_parse,wps_attr_build,wps_attr_process,wps_dev_attr,wps_enrollee,wps_registrar}.c \
 "$h"/src/common/{wpa_common,ieee802_11_common}.c "$h"/src/radius/radius.c \
 "$h"/src/utils/{os_unix,common,uuid,eloop,wpa_debug,wpabuf,bitfield,base64}.c \
 "$h"/src/crypto/{crypto_openssl,random,sha1-prf,sha256-prf,sha256-kdf,sha256,dh_groups}.c \
 -Wl,--gc-sections -lcrypto -o "$work/test-rsn-offline"
timeout 15 "$work/test-rsn-offline"
if [[ ${CHAIN:-0} == 1 ]]; then
 lib="$root/../../lib"
 "${CC:-cc}" -std=gnu11 "${flags[@]}" -pthread -DVANILLA_EXPERIMENTAL_DIRECT_HOST -DVANILLA_EXPERIMENTAL_CHAIN_HOST -I"$lib" \
   "$root/drc_pairing.c" "$root/drc_transport_host.c" "$root/test_drc_transport_host.c" \
   "$lib/vanilla.c" "$lib/util.c" "$lib"/gamepad/*.c -lm -o "$work/test-drc-chain-host"
 timeout 40 "$work/test-drc-chain-host" "$work/test-rsn-offline"
fi
