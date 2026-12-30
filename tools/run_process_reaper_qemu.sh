#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
RUN_SECONDS="${PROCESS_REAPER_RUN_SECONDS:-600}"
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"
OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_process_reaper"
SRC="$OUT/source"
BOOT="$OUT/boot"
mkdir -p "$OUT" "$BOOT/EFI/BOOT"
rm -rf "$SRC"; mkdir -p "$SRC"
(cd "$ROOT" && tar --exclude='./build' --exclude='./.git' -cf - .) | (cd "$SRC" && tar -xf -)
(cd "$SRC" && LARATIVA_USER_DEMO_VARIANT=1 LARATIVA_REAPER_STRESS_FAST=1 LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1 bash ./build.sh)
cp "$SRC/build/BOOTX64.EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
cp "$OVMF_VARS" "$OUT/OVMF_VARS.fd"
SERIAL_LOG="$OUT/serial.log"; QEMU_LOG="$OUT/qemu.log"; rm -f "$SERIAL_LOG" "$QEMU_LOG"
timeout --signal=TERM --kill-after=4s "${RUN_SECONDS}s" \
  "$QEMU" -machine q35,accel=tcg -cpu max -smp 1 -m 2048 \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
  -drive if=pflash,format=raw,file="$OUT/OVMF_VARS.fd" \
  -drive if=none,id=esp,format=raw,file="fat:rw:$BOOT" \
  -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
  -display none -serial "file:$SERIAL_LOG" -monitor none -no-reboot -no-shutdown -net none \
  >"$QEMU_LOG" 2>&1 &
QEMU_PID=$!; QEMU_STATUS=0; REAPER_MARKER='[PASS] Process reaper: 1000 create/exit cycles; free physical bytes returned to baseline.'; CLOCK_MARKER='[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.'; FOUND=0; CLOCK_FOUND=0
for _ in $(seq 1 "$RUN_SECONDS"); do
  if grep -Fq "$CLOCK_MARKER" "$SERIAL_LOG" 2>/dev/null; then CLOCK_FOUND=1; fi
  if grep -Fq "$REAPER_MARKER" "$SERIAL_LOG" 2>/dev/null; then FOUND=1; break; fi
  if ! kill -0 "$QEMU_PID" 2>/dev/null; then wait "$QEMU_PID" || QEMU_STATUS=$?; break; fi
  sleep 1
done
kill "$QEMU_PID" 2>/dev/null || true; wait "$QEMU_PID" 2>/dev/null || true
if [[ "$CLOCK_FOUND" -ne 1 ]]; then
  echo "FAIL: 15-second clock accuracy gate marker missing from reaper run (QEMU status $QEMU_STATUS)." >&2
  tail -160 "$SERIAL_LOG" >&2 || true; cat "$QEMU_LOG" >&2 || true; exit 1
fi
if [[ "$FOUND" -ne 1 ]]; then
  echo "FAIL: 1000-cycle process reaper acceptance marker missing (QEMU status $QEMU_STATUS)." >&2
  tail -160 "$SERIAL_LOG" >&2 || true; cat "$QEMU_LOG" >&2 || true; exit 1
fi
if grep -Eiq '\[FAIL\]|\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[SCHED-FAULT\]' "$SERIAL_LOG"; then
  echo 'FAIL: process reaper stress log contains a failure or kernel-fault marker.' >&2
  tail -160 "$SERIAL_LOG" >&2 || true; exit 1
fi
echo 'PASS: 1000 process create/exit cycles returned free physical memory to the post-warmup baseline.'
echo "serial: $SERIAL_LOG"
echo "qemu: $QEMU_LOG"
