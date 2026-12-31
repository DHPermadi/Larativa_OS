#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
RUN_SECONDS="${CLOCK_QEMU_RUN_SECONDS:-75}"
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_clock_accuracy"; SRC="$OUT/source"; BOOT="$OUT/boot"
mkdir -p "$OUT" "$BOOT/EFI/BOOT"; rm -rf "$SRC"; mkdir -p "$SRC"
(cd "$ROOT" && tar --exclude='./build' --exclude='./.git' -cf - .) | (cd "$SRC" && tar -xf -)
(cd "$SRC" && LARATIVA_CLOCK_VALIDATION_LONG=1 bash ./build.sh)
cp "$SRC/build/BOOTX64.EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
cp "$OVMF_VARS" "$OUT/OVMF_VARS.fd"
SERIAL="$OUT/serial.log"; QLOG="$OUT/qemu.log"; rm -f "$SERIAL" "$QLOG"
set +e
timeout --signal=TERM --kill-after=3s "${RUN_SECONDS}s" "$QEMU" \
  -machine q35,accel=tcg -cpu max -smp 1 -m 2048 \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
  -drive if=pflash,format=raw,file="$OUT/OVMF_VARS.fd" \
  -drive if=none,id=esp,format=raw,file="fat:rw:$BOOT" \
  -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
  -display none -serial "file:$SERIAL" -monitor none -no-reboot -no-shutdown -net none \
  >"$QLOG" 2>&1
QEMU_STATUS=$?
set -e
MARKER='[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.'
CLOCK_ATTEMPT_COUNT="$(grep -Ec '^\[CLOCK-CHECK\] attempt=[0-9]+/3 source=' "$SERIAL" || true)"
if [[ "$CLOCK_ATTEMPT_COUNT" -lt 1 || "$CLOCK_ATTEMPT_COUNT" -gt 3 ]]; then
  echo "FAIL: expected 1-3 clock attempt measurement lines, found $CLOCK_ATTEMPT_COUNT." >&2
  tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
fi
if ! grep -Fq "$MARKER" "$SERIAL"; then
  echo "FAIL: 15-second clock test marker missing (QEMU status $QEMU_STATUS)." >&2
  tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
fi
if ! grep -Eq 'lapic_ticks=1[5-9][0-9][0-9]|lapic_ticks=[2-9][0-9]{3,}' "$SERIAL"; then
  echo 'FAIL: long clock test did not record at least 1500 LAPIC ticks.' >&2
  tail -160 "$SERIAL" >&2 || true; exit 1
fi
if grep -Eiq '\[FAIL\]|kernel panic|double fault|triple fault' "$SERIAL"; then
  echo 'FAIL: clock test contains a kernel failure marker.' >&2; tail -160 "$SERIAL" >&2 || true; exit 1
fi
echo 'PASS: QEMU q35 15-second monotonic-clock accuracy gate.'
echo "serial: $SERIAL"; echo "qemu: $QLOG"
