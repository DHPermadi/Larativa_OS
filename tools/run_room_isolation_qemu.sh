#!/usr/bin/env bash
set -Eeuo pipefail
EFI="$1"; OVMF_CODE="$2"; OVMF_VARS="$3"; OUT="$4"
QEMU="$(printenv QEMU || echo qemu-system-x86_64)"
RUN_SECONDS="$(printenv ROOM_ISOLATION_RUN_SECONDS || echo 120)"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$OUT"
fail(){ echo "FAIL: $*" >&2; exit 1; }
command -v "$QEMU" >/dev/null 2>&1 || fail "QEMU missing"
command -v timeout >/dev/null 2>&1 || fail "timeout missing"
[[ -s "$EFI" && -s "$OVMF_CODE" && -s "$OVMF_VARS" ]] || fail "EFI/OVMF input missing"
python3 "$ROOT/tools/check_room_isolation_log.py" --self-test
sha256sum "$EFI" "$OVMF_CODE" "$OVMF_VARS" > "$OUT/input-sha256.txt"
printf 'machine=q35\naccel=tcg\ncpu=max\nsmp=1\nram_mib=2048\ntimeout_seconds=%s\n' "$RUN_SECONDS" > "$OUT/runtime-config.txt"
for boot in 1 2 3; do
 DIR="$OUT/boot-$boot"; mkdir -p "$DIR/boot/EFI/BOOT"
 cp "$EFI" "$DIR/boot/EFI/BOOT/BOOTX64.EFI"; cp "$OVMF_VARS" "$DIR/OVMF_VARS.fd"
 sha256sum "$DIR/OVMF_VARS.fd" > "$DIR/ovmf-vars.sha256"
 SERIAL="$DIR/serial.log"; QLOG="$DIR/qemu.log"; : > "$SERIAL"; : > "$QLOG"
 "$QEMU" -machine q35,accel=tcg -cpu max -smp 1 -m 2048 \
  -drive "if=pflash,format=raw,readonly=on,file=$OVMF_CODE" \
  -drive "if=pflash,format=raw,file=$DIR/OVMF_VARS.fd" \
  -drive "if=none,id=esp,format=raw,file=fat:rw:$DIR/boot" \
  -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
  -display none -serial "file:$SERIAL" -monitor none -no-reboot -no-shutdown -net none >"$QLOG" 2>&1 &
 PID=$!; DEADLINE=$((SECONDS+RUN_SECONDS)); REACHED=0
 while (( SECONDS<DEADLINE )); do
  if grep -Fq '[ROOM] PROBE_COMPLETE' "$SERIAL"; then REACHED=1; break; fi
  if grep -Fq '[FAIL] ROOM_ISOLATION' "$SERIAL" || grep -Fq '[FAIL] ROOM_B_CANARY_CHANGED' "$SERIAL" || grep -Fq '[FAIL] ROOM_REUSE_' "$SERIAL" ||
     grep -Eiq '\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[SCHED-FAULT\]' "$SERIAL"; then break; fi
  kill -0 "$PID" 2>/dev/null || break; sleep 0.25
 done
 kill -TERM "$PID" 2>/dev/null || true
 for _ in $(seq 1 30); do kill -0 "$PID" 2>/dev/null || break; sleep 0.1; done
 kill -KILL "$PID" 2>/dev/null || true; wait "$PID" 2>/dev/null || true
 sed -i 's/\r$//' "$SERIAL"
 if [[ "$REACHED" -ne 1 ]]; then echo "FAIL boot $boot timeout/fault" >&2; tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1; fi
 python3 "$ROOT/tools/check_room_isolation_log.py" "$SERIAL" | tee "$DIR/checker.log" || fail "checker boot $boot"
 grep -E '^\[ROOM\]|^\[USER\] ROOM_|^\[SECURITY\] decision=DENY task=.*violation=RING3_PAGE_FAULT|^\[PROC\] RING3_EXIT task=.*name=room-|^\[ROOM-REUSE\]' "$SERIAL" | tee "$DIR/markers.log"
 echo PASS > "$DIR/verdict.txt"; echo "PASS: room isolation boot $boot"
done
echo PASS > "$OUT/verdict.txt"
echo "PASS: three independent QEMU/OVMF boots."
