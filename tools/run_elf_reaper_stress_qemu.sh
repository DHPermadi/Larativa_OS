#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
RUN_SECONDS="${ELF_REAPER_QEMU_RUN_SECONDS:-600}"
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_elf_reaper_stress"; SRC="$OUT/source"; BOOT="$OUT/boot"
rm -rf "$SRC" "$BOOT"; mkdir -p "$BOOT/EFI/BOOT"
if [[ -n "${ELF_REAPER_EFI:-}" ]]; then
  [[ -f "$ELF_REAPER_EFI" ]] || { echo "ERROR: ELF_REAPER_EFI does not exist: $ELF_REAPER_EFI" >&2; exit 2; }
  cp "$ELF_REAPER_EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
  echo "Using supplied ELF reaper EFI candidate: $ELF_REAPER_EFI"
else
  mkdir -p "$SRC"
  (cd "$ROOT" && tar --exclude='./build' --exclude='./.git' -cf - .) | (cd "$SRC" && tar -xf -)
  (cd "$SRC" && LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1 LARATIVA_PROCESS_REAPER_ELF_STRESS=1 LARATIVA_ELF_LOADER_SMOKE=1 LARATIVA_REAPER_STRESS_FAST=1 bash ./build.sh)
  cp "$SRC/build/BOOTX64.EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
fi
cp "$OVMF_VARS" "$OUT/OVMF_VARS.fd"
SERIAL="$OUT/serial.log"; QLOG="$OUT/qemu.log"; rm -f "$SERIAL" "$QLOG"
set +e
timeout --signal=TERM --kill-after=4s "${RUN_SECONDS}s" "$QEMU" \
  -machine q35,accel=tcg -cpu max -smp 1 -m 2048 \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
  -drive if=pflash,format=raw,file="$OUT/OVMF_VARS.fd" \
  -drive if=none,id=esp,format=raw,file="fat:rw:$BOOT" \
  -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
  -display none -serial "file:$SERIAL" -monitor none -no-reboot -no-shutdown -net none \
  >"$QLOG" 2>&1
QEMU_STATUS=$?
set -e
require_marker() { local marker="$1" label="$2"; if ! grep -Fq "$marker" "$SERIAL" 2>/dev/null; then echo "FAIL: $label marker missing (QEMU status $QEMU_STATUS)." >&2; tail -180 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1; fi; }
CLOCK_ATTEMPT_COUNT="$(grep -Ec '^\[CLOCK-CHECK\] attempt=[0-9]+/3 source=' "$SERIAL" || true)"
if [[ "$CLOCK_ATTEMPT_COUNT" -lt 1 || "$CLOCK_ATTEMPT_COUNT" -gt 3 ]]; then
  echo "FAIL: expected 1-3 clock attempt measurement lines, found $CLOCK_ATTEMPT_COUNT." >&2
  tail -180 "$SERIAL" >&2 || true
  exit 1
fi
require_marker '[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.' 'clock gate'
require_marker '[REAPER] Boot process records drained before warm-up;' 'boot-process drain'
require_marker '[REAPER] Boot scheduler task resources drained; pending_boot_tasks=0;' 'boot scheduler task-resource drain'
require_marker '[REAPER] Baseline captured after boot drain and warm-up reap;' 'post-warm-up baseline'
require_marker '[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.' 'ELF loader smoke'
require_marker '[PASS] ELF process reaper: 1000 create/exit cycles; free physical bytes returned to baseline.' 'ELF 1000-cycle reaper'
if grep -Eiq '\[FAIL\]|\[ELF-FAIL\]|\[ELF-REAPER-FAIL\]|\[PROC-FAULT\]|\[ELF-FAULT\]|\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[SCHED-FAULT\]' "$SERIAL"; then
  echo 'FAIL: ELF reaper stress log contains a failure or kernel fault.' >&2; tail -180 "$SERIAL" >&2 || true; exit 1
fi
echo 'PASS: 1000 multi-page ELF create/exit/reap cycles returned free physical memory to baseline.'
echo "serial: $SERIAL"; echo "qemu: $QLOG"
