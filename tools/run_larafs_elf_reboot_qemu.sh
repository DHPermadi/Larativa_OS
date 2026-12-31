#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
BOOT_TIMEOUT="${LARAFS_ELF_BOOT_TIMEOUT_SECONDS:-75}"
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_larafs_elf_reboot"; mkdir -p "$OUT"
IMAGE="$OUT/larafs-elf-persistent-test.img"
LARATIVA_ELF_LOADER_SMOKE=1 LARATIVA_LARAFS_ELF_REBOOT_TEST=1 bash "$ROOT/build.sh"
FIXTURE="$ROOT/build/ELF_SMOKE_IMAGE.ELF"
[[ -s "$FIXTURE" ]] || { echo 'ERROR: generated ELF fixture is missing.' >&2; exit 1; }
python3 "$ROOT/tools/mk_larafs_image.py" --output "$IMAGE" --size-mib 32 --elf-file "$FIXTURE"
BOOT="$OUT/boot"; mkdir -p "$BOOT/EFI/BOOT"; cp "$ROOT/build/BOOTX64.EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
sha256sum "$ROOT/build/BOOTX64.EFI" "$FIXTURE" "$IMAGE" > "$OUT/SHA256SUMS.txt"
cp "$ROOT/build/TOOLCHAIN.txt" "$OUT/TOOLCHAIN.txt"
run_boot() {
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
    -device nvme,drive=nvmedrive,serial=LARATIVA-ELF-VFS-PERSIST \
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
    echo "FAIL: LaraFS ELF $phase boot lacks clock PASS marker (QEMU status $status)." >&2
    tail -180 "$serial" >&2 || true; cat "$qlog" >&2 || true; return 1
  fi
  if [[ "$found" -ne 1 ]]; then
    echo "FAIL: LaraFS ELF $phase marker missing (QEMU status $status)." >&2
    tail -180 "$serial" >&2 || true; cat "$qlog" >&2 || true; return 1
  fi
  echo "PASS: LaraFS ELF $phase boot marker observed."
}
run_boot first '[TEST] LARAFS ELF fixture written, flushed and read back; reboot VM with the same disposable disk.'
if grep -Fq '[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.' "$OUT/first.serial.log"; then
  echo 'FAIL: ELF process executed during first-boot persistence phase.' >&2; exit 1
fi
run_boot second '[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.'
grep -Fq '[TEST] LARAFS ELF fixture survived a separate UEFI boot; next stage will load it through VFS.' "$OUT/second.serial.log"
grep -Fq '[TEST] Static PIC ELF64 process scheduled from LaraFS after reboot.' "$OUT/second.serial.log"
grep -Fq '[ELF-VFS] Temporary file buffer released after process image ownership transfer.' "$OUT/second.serial.log"
grep -Fq '[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.' "$OUT/second.serial.log"
if grep -Eq '\[(PANIC|FATAL|ELF-VFS-FAULT)\]' "$OUT/first.serial.log" "$OUT/second.serial.log"; then
  echo 'FAIL: fatal/panic/temporary-buffer fault marker found in serial output.' >&2
  exit 1
fi
cat "$OUT/first.serial.log" "$OUT/second.serial.log" > "$OUT/COMBINED_SERIAL.log"
echo 'PASS: ELF bytes were written and flushed on boot 1, survived reboot on the same disposable LaraFS disk, loaded from VFS, and executed on boot 2.'
