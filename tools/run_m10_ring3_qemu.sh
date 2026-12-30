#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
RUN_SECONDS="${M10_RUN_SECONDS:-60}"

if ! command -v "$QEMU" >/dev/null 2>&1; then
  echo "ERROR: $QEMU is not installed or not in PATH." >&2
  exit 2
fi
find_first() {
  for candidate in "$@"; do
    if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi
  done
  return 1
}
OVMF_CODE="${OVMF_CODE:-}"
OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then
  OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd /usr/share/qemu/OVMF_CODE.fd)" || {
    echo 'ERROR: OVMF_CODE not found; set OVMF_CODE=/path/to/OVMF_CODE.fd.' >&2; exit 2;
  }
fi
if [[ -z "$OVMF_VARS" ]]; then
  OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd /usr/share/qemu/OVMF_VARS.fd)" || {
    echo 'ERROR: OVMF_VARS not found; set OVMF_VARS=/path/to/OVMF_VARS.fd.' >&2; exit 2;
  }
fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }

OUT="$ROOT/build/qemu_m10_ring3"
mkdir -p "$OUT"
PASS_COUNT=0
for variant in 1 2 3; do
  SRC="$OUT/source_variant_$variant"
  rm -rf "$SRC"
  mkdir -p "$SRC"
  (cd "$ROOT" && tar --exclude='./build' --exclude='./.git' -cf - .) | (cd "$SRC" && tar -xf -)
  echo "[M10] Building demo variant $variant in isolated source copy"
  (cd "$SRC" && LARATIVA_USER_DEMO_VARIANT="$variant" bash ./build.sh)

  BOOT="$OUT/boot_variant_$variant"
  mkdir -p "$BOOT/EFI/BOOT"
  cp "$SRC/build/BOOTX64.EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
  VARS_COPY="$OUT/OVMF_VARS_variant_$variant.fd"
  cp "$OVMF_VARS" "$VARS_COPY"
  SERIAL_LOG="$OUT/variant_$variant.serial.log"
  QEMU_LOG="$OUT/variant_$variant.qemu.log"
  rm -f "$SERIAL_LOG" "$QEMU_LOG"

  set +e
  timeout --signal=TERM --kill-after=3s "${RUN_SECONDS}s" \
    "$QEMU" \
      -machine q35,accel=tcg \
      -cpu max -smp 1 -m 2048 \
      -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
      -drive if=pflash,format=raw,file="$VARS_COPY" \
      -drive if=none,id=esp,format=raw,file="fat:rw:$BOOT" \
      -device qemu-xhci,id=xhci \
      -device usb-storage,drive=esp,bootindex=1 \
      -display none -serial "file:$SERIAL_LOG" -monitor none \
      -no-reboot -no-shutdown -net none \
      >"$QEMU_LOG" 2>&1
  QEMU_STATUS=$?
  set -e

  if [[ ! -s "$SERIAL_LOG" ]]; then
    echo "FAIL variant $variant: no serial output (QEMU status $QEMU_STATUS)." >&2
    cat "$QEMU_LOG" >&2 || true
    exit 1
  fi
  if ! grep -Fq '[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.' "$SERIAL_LOG"; then
    echo "FAIL variant $variant: 15-second clock accuracy gate marker missing." >&2
    tail -120 "$SERIAL_LOG" >&2 || true
    cat "$QEMU_LOG" >&2 || true
    exit 1
  fi
  created="$(grep -Fc '[PROC] Created isolated ring-3 task' "$SERIAL_LOG" || true)"
  user_lines="$(grep -Fc '[USER] LARATIVA ring-3 process reached syscall boundary' "$SERIAL_LOG" || true)"
  if [[ "$created" -lt 2 || "$user_lines" -lt 2 ]]; then
    echo "FAIL variant $variant: expected two ring-3 tasks and two syscall writes; created=$created user_lines=$user_lines." >&2
    tail -120 "$SERIAL_LOG" >&2 || true
    cat "$QEMU_LOG" >&2 || true
    exit 1
  fi
  if grep -Eiq 'Ring-3 process smoke tests could not be prepared|\[SCHED-FAULT\]|\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[EXCEPTION\]' "$SERIAL_LOG"; then
    echo "FAIL variant $variant: ring-3 preparation or kernel fault marker found." >&2
    tail -120 "$SERIAL_LOG" >&2 || true
    exit 1
  fi
  if ! grep -Fq '[SCHED] Starting interrupt-driven task switching.' "$SERIAL_LOG"; then
    echo "FAIL variant $variant: scheduler start marker missing." >&2
    tail -120 "$SERIAL_LOG" >&2 || true
    exit 1
  fi
  if [[ "$variant" -ge 2 ]] && ! grep -Fq '[PASS] M10 ring-3 timer preemption reached 1024 user-context selections.' "$SERIAL_LOG"; then
    echo "FAIL variant $variant: ring-3 timer-preemption marker missing." >&2
    tail -120 "$SERIAL_LOG" >&2 || true
    exit 1
  fi
  echo "PASS variant $variant: two CPL3 tasks reached SYS_WRITE; no scheduler/kernel faults.$([[ "$variant" -ge 2 ]] && echo ' Timer preemption marker observed.' || true)"
  echo "  serial: $SERIAL_LOG"
  echo "  qemu:   $QEMU_LOG"
  PASS_COUNT=$((PASS_COUNT + 1))
done

[[ "$PASS_COUNT" -eq 3 ]]
echo 'PASS: M10 ring-3 QEMU acceptance variants 1 (yield/exit), 2 (timer-preempted loop), 3 (zero user RSP loop).'
