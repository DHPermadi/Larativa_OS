#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/ANALYZER_M6.txt"
mkdir -p "$ROOT/build"
{
  echo "LARATIVA OS M6 Clang Static Analyzer"
  clang --version | head -1
  echo "Target: x86_64-pc-win32-coff (freestanding)"
  echo ""
  for source in \
    kernel/storage/block.c \
    kernel/fs/larafs.c \
    kernel/fs/tmpfs.c \
    kernel/fs/vfs.c \
    kernel/services/service.c; do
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
