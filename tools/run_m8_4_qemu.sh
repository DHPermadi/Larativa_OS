#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
RUN_SECONDS="${M8_RUN_SECONDS:-120}"

if ! command -v "$QEMU" >/dev/null 2>&1; then
  echo "ERROR: $QEMU is not installed or not in PATH." >&2
  exit 2
fi

find_first() {
  for candidate in "$@"; do
    if [[ -n "$candidate" && -f "$candidate" ]]; then
      printf '%s\n' "$candidate"
      return 0
    fi
  done
  return 1
}

OVMF_CODE="${OVMF_CODE:-}"
OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then
  OVMF_CODE="$(find_first \
    /usr/share/OVMF/OVMF_CODE.fd \
    /usr/share/OVMF/OVMF_CODE_4M.fd \
    /usr/share/edk2/x64/OVMF_CODE.fd \
    /usr/share/qemu/OVMF_CODE.fd)" || {
      echo "ERROR: OVMF_CODE firmware not found. Set OVMF_CODE=/path/to/OVMF_CODE.fd." >&2
      exit 2
    }
fi
if [[ -z "$OVMF_VARS" ]]; then
  OVMF_VARS="$(find_first \
    /usr/share/OVMF/OVMF_VARS.fd \
    /usr/share/OVMF/OVMF_VARS_4M.fd \
    /usr/share/edk2/x64/OVMF_VARS.fd \
    /usr/share/qemu/OVMF_VARS.fd)" || {
      echo "ERROR: OVMF_VARS firmware not found. Set OVMF_VARS=/path/to/OVMF_VARS.fd." >&2
      exit 2
    }
fi

EFI="$ROOT/build/BOOTX64.EFI"
if [[ ! -f "$EFI" ]]; then
  echo "ERROR: $EFI not found; run build.sh first." >&2
  exit 2
fi

OUT="$ROOT/build/qemu_m8_4"
BOOT="$OUT/boot"
mkdir -p "$BOOT/EFI/BOOT"
cp "$EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
cp "$OVMF_VARS" "$OUT/OVMF_VARS.fd"
SERIAL_LOG="$OUT/serial.log"
QEMU_LOG="$OUT/qemu.log"
rm -f "$SERIAL_LOG" "$QEMU_LOG"

# QEMU's vvfat backend exposes the boot directory as a writable FAT volume.
# TCG is deliberate: the test does not require /dev/kvm.
set +e
timeout --signal=TERM --kill-after=3s "${RUN_SECONDS}s" \
  "$QEMU" \
    -machine q35,accel=tcg \
    -cpu max \
    -smp 1 \
    -m 2048 \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$OUT/OVMF_VARS.fd" \
    -drive if=none,id=esp,format=raw,file="fat:rw:$BOOT" \
    -device qemu-xhci,id=xhci \
    -device usb-storage,drive=esp,bootindex=1 \
    -display none \
    -serial "file:$SERIAL_LOG" \
    -monitor none \
    -no-reboot \
    -no-shutdown \
    -net none \
    >"$QEMU_LOG" 2>&1
QEMU_STATUS=$?
set -e

if [[ ! -s "$SERIAL_LOG" ]]; then
  echo "ERROR: no serial output captured. Inspect $QEMU_LOG" >&2
  cat "$QEMU_LOG" >&2 || true
  exit 1
fi

if ! grep -Fq '[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.' "$SERIAL_LOG"; then
  echo "FAIL: 15-second clock accuracy gate marker was not observed (qemu exit=$QEMU_STATUS)." >&2
  tail -120 "$SERIAL_LOG" >&2 || true
  cat "$QEMU_LOG" >&2 || true
  exit 1
fi

if ! grep -Fq '[PASS] M8.4 runtime self-test: >=8192 context switches; worker A executed; worker B executed; IPC sender/receiver/payload verified.' "$SERIAL_LOG"; then
  echo "FAIL: runtime self-test PASS marker was not observed (qemu exit=$QEMU_STATUS)." >&2
  echo "Inspect: $SERIAL_LOG and $QEMU_LOG" >&2
  tail -100 "$SERIAL_LOG" >&2 || true
  cat "$QEMU_LOG" >&2 || true
  exit 1
fi

if grep -Eiq '\[(EXCEPTION|SCHED-FAULT|FAIL|LARATIVA KERNEL PANIC)\]|double fault|vector[[:space:]]*=[[:space:]]*8([[:space:]]|$)' "$SERIAL_LOG"; then
  echo "FAIL: error/fault marker found despite runtime self-test marker." >&2
  tail -100 "$SERIAL_LOG" >&2
  exit 1
fi

echo "PASS: M8.4 booted under QEMU/OVMF (TCG), at least 8192 switches completed, both workers ran, and IPC sender/receiver/payload matched."
echo "Serial log: $SERIAL_LOG"
echo "QEMU log:   $QEMU_LOG"
