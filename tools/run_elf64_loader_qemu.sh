#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
RUN_SECONDS="${ELF64_QEMU_RUN_SECONDS:-90}"
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_elf64_loader"; SRC="$OUT/source"; BOOT="$OUT/boot"
rm -rf "$SRC" "$BOOT"; mkdir -p "$SRC" "$BOOT/EFI/BOOT"
(cd "$ROOT" && tar --exclude='./build' --exclude='./.git' -cf - .) | (cd "$SRC" && tar -xf -)
(cd "$SRC" && LARATIVA_ELF_LOADER_SMOKE=1 LARATIVA_ELF_LOADER_FIRST=1 bash ./build.sh)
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
require_marker() {
  local marker="$1" label="$2"
  if ! grep -Fq "$marker" "$SERIAL" 2>/dev/null; then
    echo "FAIL: $label marker missing (QEMU status $QEMU_STATUS)." >&2
    tail -180 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
  fi
}
require_marker '[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.' 'boot clock validation'
require_marker '[TEST] ELF loader first-user-process gate active; demo ring-3 tasks are skipped.' 'first user process gate'
require_marker '[ELF] Loaded static ELF64 process task' 'ELF loader creation'
require_marker '[TEST] Static PIC ELF64 RX/RW/BSS smoke process scheduled.' 'ELF smoke task scheduling'
require_marker '[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.' 'ring-3 execution and BSS verification'
if grep -Fq '[PROC] Two ring-3 test processes prepared' "$SERIAL"; then
  echo 'FAIL: first-process ELF gate unexpectedly created demo ring-3 tasks first.' >&2
  tail -180 "$SERIAL" >&2 || true; exit 1
fi
FIRST_GATE_LINE="$(grep -nF '[TEST] ELF loader first-user-process gate active;' "$SERIAL" | head -1 | cut -d: -f1)"
ELF_LOAD_LINE="$(grep -nF '[ELF] Loaded static ELF64 process task' "$SERIAL" | head -1 | cut -d: -f1)"
if [[ -z "$FIRST_GATE_LINE" || -z "$ELF_LOAD_LINE" || "$FIRST_GATE_LINE" -ge "$ELF_LOAD_LINE" ]]; then
  echo 'FAIL: first-process gate marker did not precede ELF load.' >&2
  tail -180 "$SERIAL" >&2 || true; exit 1
fi
if grep -Eiq '\[FAIL\]|\[ELF-FAULT\]|\[SCHED-FAULT\]|\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[EXCEPTION\]' "$SERIAL"; then
  echo 'FAIL: ELF64 QEMU smoke log contains a kernel/process failure.' >&2
  tail -180 "$SERIAL" >&2 || true; exit 1
fi
echo 'PASS: ELF64 static PIC ET_DYN loader QEMU+OVMF smoke (RX, RW, multi-page BSS, ring-3 syscall and exit).'
echo "serial: $SERIAL"; echo "qemu: $QLOG"
