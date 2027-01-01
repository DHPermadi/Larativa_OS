#!/usr/bin/env bash
set -Eeuo pipefail
EFI="$1"; OVMF_CODE="$2"; OVMF_VARS="$3"; OUT="$4"
QEMU="qemu-system-x86_64"; RUN_SECONDS=120
mkdir -p "$OUT" "$OUT/boot/EFI/BOOT"
cp "$EFI" "$OUT/boot/EFI/BOOT/BOOTX64.EFI"
cp "$OVMF_VARS" "$OUT/OVMF_VARS.fd"
SERIAL="$OUT/serial.log"; QLOG="$OUT/qemu.log"
printf 'NOT RUN\n' > "$OUT/verdict.txt"; : > "$SERIAL"; : > "$QLOG"
fail() {
  printf 'FAIL\n' > "$OUT/verdict.txt"
  echo "failure=$1" > "$OUT/result.txt"
  echo "FAIL: $1" >&2
  [[ ! -s "$SERIAL" ]] || tail -160 "$SERIAL" >&2
  [[ ! -s "$QLOG" ]] || tail -80 "$QLOG" >&2
  exit 1
}
command -v "$QEMU" >/dev/null 2>&1 || fail "QEMU not found"
[[ -s "$EFI" && -f "$OVMF_CODE" && -f "$OVMF_VARS" ]] || fail "EFI/OVMF input missing"
sha256sum "$EFI" > "$OUT/efi-sha256.txt"
printf 'accelerator=tcg\nrun_timeout_seconds=%s\n' "$RUN_SECONDS" > "$OUT/runtime-config.txt"
"$QEMU" -machine q35,accel=tcg -cpu max -smp 1 -m 2048 -vga std \
  -drive "if=pflash,format=raw,readonly=on,file=$OVMF_CODE" \
  -drive "if=pflash,format=raw,file=$OUT/OVMF_VARS.fd" \
  -drive "if=none,id=esp,format=raw,file=fat:rw:$OUT/boot" \
  -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
  -display none -serial "file:$SERIAL" -monitor none -no-reboot -no-shutdown -net none >"$QLOG" 2>&1 &
QEMU_PID=$!
cleanup() {
  kill -TERM "$QEMU_PID" 2>/dev/null || true
  for _ in $(seq 1 30); do kill -0 "$QEMU_PID" 2>/dev/null || break; sleep 0.1; done
  kill -KILL "$QEMU_PID" 2>/dev/null || true
  wait "$QEMU_PID" 2>/dev/null || true
}
trap cleanup EXIT
deadline=$((SECONDS + RUN_SECONDS))
while (( SECONDS < deadline )); do
  grep -Fq '[PASS] MB_MEMORY_BOUNDARY ALL_RING3_MEMORY_BOUNDARY_NEGATIVE_TESTS' "$SERIAL" && break
  kill -0 "$QEMU_PID" 2>/dev/null || fail "QEMU exited before boundary monitor PASS"
  if grep -Eiq '\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[EXCEPTION\]' "$SERIAL"; then fail "kernel exception/panic/double-fault marker detected"; fi
  sleep 0.25
done
grep -Fq '[PASS] MB_MEMORY_BOUNDARY ALL_RING3_MEMORY_BOUNDARY_NEGATIVE_TESTS' "$SERIAL" || fail "timed out waiting for all ring-3 tests"
task_id() {
  local line
  line="$(grep -F "[SECURITY-TEST] Spawned fixture $1 task=" "$SERIAL" | tail -1 || true)"
  [[ -n "$line" ]] || return 1
  sed -E 's/.* task=([0-9]+).*/\1/' <<<"$line"
}
assert_event() {
  local name="$1" violation="$2" id
  id="$(task_id "$name")" || fail "fixture task ID missing: $name"
  grep -F "[SECURITY] decision=DENY task=$id violation=$violation " "$SERIAL" | grep -Fq 'action=TERMINATE_TASK' || fail "$name missing $violation/TERMINATE_TASK"
  grep -F "[PROC] RING3_EXIT task=$id " "$SERIAL" || fail "$name was not terminated/reaped"
  echo "PASS $name task=$id violation=$violation action=TERMINATE_TASK" >> "$OUT/negative-tests.txt"
}
writes="$(grep -Fc '[PASS] RING3_WRITE accepted task=' "$SERIAL" || true)"
yields="$(grep -Fc '[PASS] RING3_YIELD accepted task=' "$SERIAL" || true)"
normal_exits="$(grep -F '[PROC] RING3_EXIT task=' "$SERIAL" | grep -Fc 'name=user-demo-' || true)"
[[ "$writes" -ge 2 ]] || fail "normal apps WRITE marker count=$writes"
[[ "$yields" -ge 2 ]] || fail "normal apps YIELD marker count=$yields"
[[ "$normal_exits" -ge 2 ]] || fail "normal apps EXIT marker count=$normal_exits"
grep -Fq '[READY] APIC + periodic timer + round-robin scheduler + per-task IPC prepared.' "$SERIAL" || fail "kernel scheduler not READY"
printf 'PASS normal-apps WRITE=%s YIELD=%s EXIT=%s\n' "$writes" "$yields" "$normal_exits" > "$OUT/normal-apps.txt"
assert_event mb-kernel-read RING3_PAGE_FAULT
assert_event mb-kernel-write RING3_PAGE_FAULT
assert_event mb-process-read-b RING3_PAGE_FAULT
assert_event mb-process-write-b RING3_PAGE_FAULT
assert_event mb-mmio-read RING3_PAGE_FAULT
assert_event mb-port-io RING3_GENERAL_PROTECTION
pointer_id="$(task_id mb-syscall-invalid-write)" || fail "invalid WRITE task ID missing"
pointer_lines="$(grep -F "[SECURITY] decision=DENY task=$pointer_id violation=SYSCALL_WRITE_POINTER " "$SERIAL" || true)"
[[ "$(printf '%s\n' "$pointer_lines" | grep -c 'violation=SYSCALL_WRITE_POINTER' || true)" -eq 4 ]] || fail "expected four invalid pointer events"
[[ "$(printf '%s\n' "$pointer_lines" | grep -c 'action=RETURN_EFAULT' || true)" -eq 4 ]] || fail "all invalid pointer events must return -EFAULT"
grep -Fq '[USER] PASS MB WRITE NULL/unmapped/overflow/cross-page pointers all returned -EFAULT' "$SERIAL" || fail "ring-3 app did not verify four -EFAULT returns"
grep -F "[PROC] RING3_EXIT task=$pointer_id " "$SERIAL" || fail "invalid WRITE fixture did not exit"
echo "PASS mb-syscall-invalid-write task=$pointer_id NULL/unmapped/overflow/cross-page -EFAULT x4" >> "$OUT/negative-tests.txt"
grep -Fq '[USER] PASS MB process B private canary survived both cross-process attacks' "$SERIAL" || fail "process-B private canary was not preserved"
grep -Fq '[PASS] MB_MEMORY_BOUNDARY KERNEL_CANARY_UNCHANGED' "$SERIAL" || fail "kernel canary changed/not checked"
grep -Fq '[PASS] MB_MEMORY_BOUNDARY DIRECT_PORT_IO_GENERAL_PROTECTION' "$SERIAL" || fail "port I/O GP monitor marker missing"
grep -Fq '[PASS] MB_MEMORY_BOUNDARY WRITE_NULL_UNMAPPED_OVERFLOW_CROSS_PAGE_ALL_EFAULT' "$SERIAL" || fail "invalid pointer monitor marker missing"
owner_id="$(task_id mb-private-owner-b)" || fail "private owner task ID missing"
grep -F "[PROC] RING3_EXIT task=$owner_id " "$SERIAL" || fail "private owner did not survive and exit"
echo "PASS kernel-canary unchanged" >> "$OUT/negative-tests.txt"
echo "PASS process-B private canary unchanged" >> "$OUT/negative-tests.txt"
printf 'PASS\n' > "$OUT/verdict.txt"
{
  echo "verdict=PASS"; echo "page_fault_events=5"; echo "general_protection_events=1"; echo "invalid_write_pointer_events=4"
  echo "normal_app_write_markers=$writes"; echo "normal_app_yield_markers=$yields"; echo "normal_app_exit_markers=$normal_exits"
  echo "qemu_accelerator=tcg"; echo "scope=QEMU/OVMF only; no hardware claim"
} > "$OUT/result.txt"
echo "PASS: M10 ring-3 memory-boundary QEMU acceptance."
