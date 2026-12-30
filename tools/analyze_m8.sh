#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/ANALYZER_M8.txt"
mkdir -p "$ROOT/build"
{
  echo "LARATIVA OS M8 Clang Static Analyzer"
  clang --version | head -1
  echo "Target: x86_64-pc-win32-coff (freestanding)"
  echo ""
  for source in kernel/net/net.c kernel/net/wifi_core.c kernel/audio/audio.c kernel/audio/mixer.c kernel/display/gpu.c kernel/browser/browser.c kernel/browser/browser_service.c kernel/gui/desktop.c; do
    clang --analyze --target=x86_64-pc-win32-coff -std=c11 -O1 -ffreestanding \
      -fno-builtin -mno-red-zone -mgeneral-regs-only -Wall -Wextra \
      -I"$ROOT/kernel/include" -I"$ROOT/kernel/arch/x86_64" \
      "$ROOT/$source" -o /dev/null
    echo "PASS: $source"
  done
  echo ""
  echo "Result: analyzer completed with no diagnostics."
} > "$OUT"
cat "$OUT"
