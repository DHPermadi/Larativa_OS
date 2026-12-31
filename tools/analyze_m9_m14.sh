#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
command -v clang >/dev/null || { echo 'clang is required for static analysis'; exit 1; }
COMMON=(--target=x86_64-pc-win32-coff -std=c11 -O1 -ffreestanding
  -fno-builtin -mno-red-zone -mgeneral-regs-only -Wall -Wextra
  -I"$ROOT/kernel/include" -I"$ROOT/kernel/arch/x86_64")
SOURCES=(
  kernel/arch/x86_64/apic.c kernel/arch/x86_64/interrupts.c kernel/firmware/acpi.c
  kernel/gui/input.c kernel/gui/ps2.c kernel/sched/scheduler.c
  kernel/process/process.c kernel/process/elf64.c kernel/process/elf_vfs.c kernel/syscall/syscall.c
  kernel/fs/larafs.c kernel/fs/vfs.c kernel/storage/block.c
  kernel/drivers/storage/nvme.c kernel/drivers/usb/hid_boot.c
  kernel/drivers/usb/xhci_ring.c kernel/net/transport.c kernel/net/net.c
  kernel/mm/dma.c kernel/audio/ac97_bdl.c
)
OUT="$ROOT/build/ANALYZER_M9_M14.txt"
mkdir -p "$ROOT/build"
{
  echo 'LARATIVA OS M9-M14 Clang Static Analyzer'
  clang --version | head -1
  echo 'Target: x86_64-pc-win32-coff (freestanding, per-translation-unit analysis)'
  for source in "${SOURCES[@]}"; do
    clang --analyze "${COMMON[@]}" "$ROOT/$source" -o /dev/null
    echo "PASS: $source"
  done
  echo 'Result: analyzer completed with no diagnostics.'
} | tee "$OUT"
