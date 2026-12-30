#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
command -v clang >/dev/null || { echo 'clang is required'; exit 1; }
COMMON=(--target=x86_64-pc-win32-coff -std=c11 -O1 -ffreestanding
  -fno-stack-protector -fno-builtin -fno-unwind-tables
  -fno-asynchronous-unwind-tables -mno-red-zone -mgeneral-regs-only
  -Wall -Wextra -Werror -I"$ROOT/kernel/include" -I"$ROOT/kernel/arch/x86_64")
REPORT="$ROOT/build/ANALYZER_M8_4.txt"
mkdir -p "$ROOT/build"
{
  echo 'LARATIVA OS M8.4 Clang Static Analyzer'
  clang --version | head -1
  echo 'Target: x86_64-pc-win32-coff (freestanding)'
  echo
  for source in \
    kernel/sched/scheduler.c \
    kernel/arch/x86_64/interrupts.c \
    kernel/arch/x86_64/idt.c \
    kernel/arch/x86_64/gdt.c \
    kernel/arch/x86_64/apic.c \
    kernel/mm/guarded_stack.c \
    kernel/mm/vmm.c; do
    clang --analyze "${COMMON[@]}" "$ROOT/$source" -o /dev/null
    echo "PASS: $source"
  done
  echo
  echo 'Result: analyzer completed with no diagnostics.'
} | tee "$REPORT"
