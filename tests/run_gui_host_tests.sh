#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_graphics_host.c" "$ROOT/kernel/gui/graphics.c" -o "$TMP/test_graphics"
"$TMP/test_graphics"
clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_input_host.c" "$ROOT/kernel/gui/input.c" -o "$TMP/test_input"
"$TMP/test_input"
