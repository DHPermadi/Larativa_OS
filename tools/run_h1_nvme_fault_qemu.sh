#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
RUN_SECONDS="${H1_RUN_SECONDS:-90}"
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_h1_nvme_fault"; mkdir -p "$OUT"
IMAGE="$OUT/nvme-test.img"
truncate -s 32M "$IMAGE"
PASS=0
for mode in timeout badcid; do
  SRC="$OUT/source_$mode"; rm -rf "$SRC"; mkdir -p "$SRC"
  (cd "$ROOT" && tar --exclude='./build' --exclude='./.git' -cf - .) | (cd "$SRC" && tar -xf -)
  (cd "$SRC" && LARATIVA_NVME_FAULT_INJECTION="$mode" bash ./build.sh)
  BOOT="$OUT/boot_$mode"; mkdir -p "$BOOT/EFI/BOOT"; cp "$SRC/build/BOOTX64.EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
  VARS="$OUT/OVMF_VARS_$mode.fd"; cp "$OVMF_VARS" "$VARS"
  SERIAL="$OUT/$mode.serial.log"; QLOG="$OUT/$mode.qemu.log"; rm -f "$SERIAL" "$QLOG"
  timeout --signal=TERM --kill-after=3s "${RUN_SECONDS}s" "$QEMU" \
    -machine q35,accel=tcg -cpu max -smp 1 -m 2048 \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$VARS" \
    -drive if=none,id=esp,format=raw,file="fat:rw:$BOOT" \
    -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
    -drive if=none,id=nvmedrive,format=raw,file="$IMAGE" \
    -device nvme,drive=nvmedrive,serial=LARATIVA-H1-TEST \
    -display none -serial "file:$SERIAL" -monitor none -no-reboot -no-shutdown -net none \
    >"$QLOG" 2>&1 &
  QPID=$!; STATUS=0; CLOCK_FOUND=0; MARKER="[PASS] H1 injected $([ "$mode" = timeout ] && echo 'timeout' || echo 'bad completion CID') quarantined NVMe queue and revoked bus mastering."
  FOUND=0
  CLOCK_MARKER='[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.'
  for _ in $(seq 1 "$RUN_SECONDS"); do
    if grep -Fq "$CLOCK_MARKER" "$SERIAL" 2>/dev/null; then CLOCK_FOUND=1; fi
    if grep -Fq "$MARKER" "$SERIAL" 2>/dev/null; then FOUND=1; break; fi
    if ! kill -0 "$QPID" 2>/dev/null; then wait "$QPID" || STATUS=$?; break; fi
    sleep 1
  done
  kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true
  if [[ "$CLOCK_FOUND" -ne 1 ]]; then
    echo "FAIL: H1 $mode 15-second clock accuracy gate marker missing (QEMU status $STATUS)." >&2
    tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
  fi
  if [[ "$FOUND" -ne 1 ]]; then
    echo "FAIL: H1 $mode injection acceptance marker missing (QEMU status $STATUS)." >&2
    tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
  fi
  if grep -Eiq '\[FAIL\]|\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[SCHED-FAULT\]' "$SERIAL"; then
    echo "FAIL: H1 $mode injection log contains failure or kernel fault." >&2; tail -160 "$SERIAL" >&2 || true; exit 1
  fi
  echo "PASS: H1 $mode injection quarantined NVMe and revoked PCI bus mastering."
  PASS=$((PASS + 1))
done
[[ "$PASS" -eq 2 ]]
echo 'PASS: H1 timeout and bad-CID fault-injection QEMU variants completed.'
