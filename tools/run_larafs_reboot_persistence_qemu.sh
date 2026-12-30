#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
BOOT_TIMEOUT="${LARAFS_BOOT_TIMEOUT_SECONDS:-60}"
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_larafs_reboot"; mkdir -p "$OUT"
IMAGE="$OUT/larafs-persistent-test.img"
python3 "$ROOT/tools/mk_larafs_image.py" --output "$IMAGE" --size-mib 32
SRC="$OUT/source"; rm -rf "$SRC"; mkdir -p "$SRC"
(cd "$ROOT" && tar --exclude='./build' --exclude='./.git' -cf - .) | (cd "$SRC" && tar -xf -)
(cd "$SRC" && LARATIVA_LARAFS_REBOOT_TEST=1 bash ./build.sh)
BOOT="$OUT/boot"; mkdir -p "$BOOT/EFI/BOOT"; cp "$SRC/build/BOOTX64.EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
run_phase() {
  local phase="$1" marker="$2"
  local vars="$OUT/OVMF_VARS_$phase.fd" serial="$OUT/$phase.serial.log" qlog="$OUT/$phase.qemu.log"
  cp "$OVMF_VARS" "$vars"; rm -f "$serial" "$qlog"
  timeout --signal=TERM --kill-after=3s "${BOOT_TIMEOUT}s" "$QEMU" \
    -machine q35,accel=tcg -cpu max -smp 1 -m 2048 \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$vars" \
    -drive if=none,id=esp,format=raw,file="fat:rw:$BOOT" \
    -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
    -drive if=none,id=nvmedrive,format=raw,file="$IMAGE" \
    -device nvme,drive=nvmedrive,serial=LARATIVA-LARAFS-PERSIST \
    -display none -serial "file:$serial" -monitor none -no-reboot -no-shutdown -net none \
    >"$qlog" 2>&1 &
  local qpid=$! found=0 status=0
  for _ in $(seq 1 "$BOOT_TIMEOUT"); do
    if grep -Fq "$marker" "$serial" 2>/dev/null; then found=1; break; fi
    if ! kill -0 "$qpid" 2>/dev/null; then wait "$qpid" || status=$?; break; fi
    sleep 1
  done
  kill "$qpid" 2>/dev/null || true; wait "$qpid" 2>/dev/null || true
  if ! grep -Fq '[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.' "$serial" 2>/dev/null; then
    echo "FAIL: LARAFS persistence phase $phase clock accuracy marker missing (QEMU status $status)." >&2
    tail -180 "$serial" >&2 || true; cat "$qlog" >&2 || true; return 1
  fi
  if [[ "$found" -ne 1 ]]; then
    echo "FAIL: LARAFS persistence phase $phase marker missing (QEMU status $status)." >&2
    tail -180 "$serial" >&2 || true; cat "$qlog" >&2 || true; return 1
  fi
  echo "PASS: LARAFS persistence phase $phase marker observed."
}
run_phase write '[TEST] LARAFS persistence phase 1 written, flushed and read back; reboot VM with the same disposable disk.'
run_phase verify '[PASS] LARAFS reboot persistence marker read back after a separate UEFI boot.'
echo 'PASS: LARAFS file bytes survived a second QEMU+OVMF boot using the same disposable NVMe disk image.'
