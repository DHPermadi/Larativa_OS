#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
COMMON=(-std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include")
clang "${COMMON[@]}" "$ROOT/tests/test_net_host.c" "$ROOT/kernel/net/net.c" -o "$TMP/test_net"
"$TMP/test_net"
clang "${COMMON[@]}" "$ROOT/tests/test_wifi_host.c" "$ROOT/kernel/net/wifi_core.c" -o "$TMP/test_wifi"
"$TMP/test_wifi"
clang "${COMMON[@]}" "$ROOT/tests/test_audio_host.c" "$ROOT/kernel/audio/mixer.c" -o "$TMP/test_audio"
"$TMP/test_audio"
clang "${COMMON[@]}" "$ROOT/tests/test_browser_host.c" "$ROOT/kernel/browser/browser.c" -o "$TMP/test_browser"
"$TMP/test_browser"
echo 'All M8 host tests passed.'
