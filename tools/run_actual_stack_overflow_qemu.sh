#!/usr/bin/env bash
set -Eeuo pipefail
POSITIVE_EFI="$1"
NEGATIVE_OWNER_EFI="$2"
NEGATIVE_HIGH_EFI="$3"
OVMF_CODE="$4"
OVMF_VARS="$5"
OUT="$6"
QEMU=qemu-system-x86_64
RUN_SECONDS=120
mkdir -p "$OUT"
fail() { echo "FAIL: $*" >&2; exit 1; }
command -v "$QEMU" >/dev/null 2>&1 || fail "QEMU missing"
for file in "$POSITIVE_EFI" "$NEGATIVE_OWNER_EFI" "$NEGATIVE_HIGH_EFI" "$OVMF_CODE" "$OVMF_VARS"; do
  [[ -s "$file" ]] || fail "missing EFI/OVMF input: $file"
done
sha256sum "$POSITIVE_EFI" "$NEGATIVE_OWNER_EFI" "$NEGATIVE_HIGH_EFI" "$OVMF_CODE" "$OVMF_VARS" > "$OUT/input-sha256.txt"
printf 'qemu=%s\nmachine=q35,accel=tcg\ncpu=max\nsmp=1\nram_mib=2048\ntimeout_seconds=%s\n' "$("$QEMU" --version | head -1)" "$RUN_SECONDS" > "$OUT/runtime-config.txt"

validate_log() {
  local serial="$1" mode="$2"
  python3 - "$serial" "$mode" <<'PY'
import re, sys
from pathlib import Path
p = Path(sys.argv[1])
mode = sys.argv[2]
text = p.read_text(errors="replace")
lines = text.splitlines()
def one(pattern, label):
    found = [re.search(pattern, line) for line in lines]
    found = [m for m in found if m]
    if len(found) != 1:
        raise SystemExit(f"FAIL: {label} count={len(found)}")
    return found[0]
def num(value):
    return int(value, 0)
if re.search(r"double fault|triple fault", text, re.I):
    raise SystemExit("FAIL: Double Fault/triple fault appeared in runtime evidence")
for marker in (
    "[PASS] M3_GUARDED_STACK_ACCEPTANCE low=1 high=1 recovery=1 cleanup=1",
    "[PASS] IST_FOUNDATION_ACCEPTANCE pf_ist=1 df_config=1 recovery=1 retained=1",
    "[READY] M8 native framebuffer desktop and local browser shell initialized.",
    "[READY] APIC + periodic timer + round-robin scheduler + per-task IPC prepared.",
):
    if marker not in text:
        raise SystemExit("FAIL: missing prerequisite/regression marker: " + marker)
armed = one(r"\[INFO\] STACK_OVERFLOW_PROBE_ARMED (.*)", "probe-armed")
fields = dict(re.findall(r"([A-Za-z_]+)=(\S+)", armed.group(1)))
task_id = int(fields["task"])
low = num(fields["low_guard"])
high = num(fields["high_guard"])
expected_rip = num(fields["expected_probe_rip"])
if fields.get("pages") != "4" or num(fields["stack_top"]) - num(fields["stack_base"]) != 4 * 4096:
    raise SystemExit("FAIL: probe is not backed by exactly four usable pages")
if mode == "positive":
    if "[LARATIVA KERNEL PANIC] Exact guarded task kernel stack overflow" not in text:
        raise SystemExit("FAIL: exact guarded-stack panic header missing")
    if not re.search(r"vector/error = 14/0x[0-9a-fA-F]+", text):
        raise SystemExit("FAIL: Page Fault vector/error evidence missing")
else:
    if "[LARATIVA KERNEL PANIC] Unhandled CPU exception" not in text:
        raise SystemExit("FAIL: expected generic Page Fault panic was not reached")
    if not re.search(r"  vector\s*= 14\b", text):
        raise SystemExit("FAIL: generic Page Fault vector 14 missing")
if mode == "positive":
    marker = one(r"\[PASS\] ACTUAL_STACK_OVERFLOW_DETECTED (.*)", "actual-overflow")
    owner = one(r"owner id/name = (\d+)/([^\s]+)", "owner")
    stack = one(r"stack = \[(0x[0-9a-fA-F]+),(0x[0-9a-fA-F]+)\) low_guard=(0x[0-9a-fA-F]+) high_guard=(0x[0-9a-fA-F]+)", "stack-bounds")
    fault = one(r"vector/error = (\d+)/(0x[0-9a-fA-F]+) CR2=(0x[0-9a-fA-F]+)", "fault")
    regs = one(r"RIP=(0x[0-9a-fA-F]+) saved_RSP=(0x[0-9a-fA-F]+) handler_RSP=(0x[0-9a-fA-F]+)", "registers")
    ist = one(r"IST4=\[(0x[0-9a-fA-F]+),(0x[0-9a-fA-F]+)\) pages=(\d+)", "ist4")
    accounting = one(r"\[INFO\] STACK_OVERFLOW_ACCOUNTING (.*)", "accounting")
    af = dict(re.findall(r"([A-Za-z_]+)=(\S+)", accounting.group(1)))
    o_base,o_top,o_low,o_high=map(num,stack.groups())
    vector,error,cr2= int(fault.group(1)),num(fault.group(2)),num(fault.group(3))
    rip,saved,handler=map(num,regs.groups())
    ist_base,ist_top,ist_pages=num(ist.group(1)),num(ist.group(2)),int(ist.group(3))
    if int(owner.group(1)) != task_id or owner.group(2) != "stack-overflow-probe":
        raise SystemExit("FAIL: actual overflow owner does not match probe task")
    if "task-kernel-stack/task-kernel-stack" not in text:
        raise SystemExit("FAIL: actual overflow stack kind/tag mismatch")
    if (o_base,o_top,o_low,o_high)!=(num(fields["stack_base"]),num(fields["stack_top"]),low,high):
        raise SystemExit("FAIL: runtime owner bounds differ from probe-armed metadata")
    if vector != 14 or error != 2 or not (low <= cr2 < low+4096) or saved != cr2:
        raise SystemExit("FAIL: vector/error/CR2/saved-RSP do not prove low-guard write")
    if rip != expected_rip:
        raise SystemExit("FAIL: RIP does not identify the deterministic overflow write")
    if not (ist_base <= handler < ist_top) or ist_pages != 4:
        raise SystemExit("FAIL: handler RSP is outside four-page IST4")
    if int(af["task_stack_tag_after"]) != int(af["task_stack_tag_before"])+1:
        raise SystemExit("FAIL: task stack allocation tag accounting delta is not one")
    if int(af["free_before"]) <= int(af["free_after_create"]) or int(af["alloc_count_after"]) <= int(af["alloc_count_before"]):
        raise SystemExit("FAIL: before/after task stack accounting is not meaningful")
    if "[PANIC] ACTUAL_STACK_OVERFLOW_FAIL_CLOSED" not in text:
        raise SystemExit("FAIL: expected fail-closed panic marker missing")
    if text.count("[PASS] ACTUAL_STACK_OVERFLOW_DETECTED") != 1:
        raise SystemExit("FAIL: actual overflow acceptance marker count invalid")
    if f"[PROC] RING3_EXIT task={task_id} " in text or "[REAPER]" in text:
        raise SystemExit("FAIL: task exit/reaper activity occurred after overflow")
    if "[PANIC] ACTUAL_STACK_OVERFLOW_FAIL_CLOSED" not in lines[-1]:
        raise SystemExit("FAIL: fail-closed panic was not the final serial output")
else:
    if "[PASS] ACTUAL_STACK_OVERFLOW_DETECTED" in text or "[PANIC] ACTUAL_STACK_OVERFLOW_FAIL_CLOSED" in text:
        raise SystemExit("FAIL: negative overflow boot emitted actual-overflow marker")
    cr2m = one(r"  CR2\s*= (0x[0-9a-fA-F]+)", "generic-cr2")
    ripm = one(r"  RIP\s*= (0x[0-9a-fA-F]+)", "generic-rip")
    rspm = one(r"  saved RSP\s*= (0x[0-9a-fA-F]+)", "generic-saved-rsp")
    cr2,rip,saved=map(lambda m:num(m.group(1)),(cr2m,ripm,rspm))
    if cr2 != num(fields["target_guard"]) or rip != expected_rip or saved == cr2:
        raise SystemExit("FAIL: negative fault address/RIP/saved-RSP do not match armed scenario")
    if "no exact current-task overflow match" not in text:
        raise SystemExit("FAIL: non-exact fault did not use generic guarded-stack panic")
    if mode == "negative-other-owner":
        target_task = int(fields["target_task"])
        if target_task == task_id or fields.get("mode") != "wrong-owner":
            raise SystemExit("FAIL: wrong-owner negative scenario not configured")
    elif mode == "negative-high-guard":
        if fields.get("mode") != "active-high-guard" or num(fields["target_guard"]) != high:
            raise SystemExit("FAIL: active-high-guard negative scenario not configured")
    else:
        raise SystemExit("FAIL: unknown negative scenario")
print("PASS:", mode, "actual guarded-stack overflow runtime evidence")
PY
}

run_vm() {
  local efi="$1" label="$2" mode="$3"
  local dir="$OUT/$label" reached=0
  mkdir -p "$dir/boot/EFI/BOOT"
  cp "$efi" "$dir/boot/EFI/BOOT/BOOTX64.EFI"
  cp "$OVMF_VARS" "$dir/OVMF_VARS.fd"
  sha256sum "$efi" "$dir/OVMF_VARS.fd" > "$dir/input-sha256.txt"
  printf 'mode=%s\ntimeout_seconds=%s\n' "$mode" "$RUN_SECONDS" > "$dir/config.txt"
  : > "$dir/serial.log"; : > "$dir/qemu.log"
  "$QEMU" -machine q35,accel=tcg -cpu max -smp 1 -m 2048 -vga std \
    -drive "if=pflash,format=raw,readonly=on,file=$OVMF_CODE" \
    -drive "if=pflash,format=raw,file=$dir/OVMF_VARS.fd" \
    -drive "if=none,id=esp,format=raw,file=fat:rw:$dir/boot" \
    -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
    -display none -serial "file:$dir/serial.log" -monitor none -no-reboot -no-shutdown -net none >"$dir/qemu.log" 2>&1 &
  local pid=$! deadline=$((SECONDS + RUN_SECONDS))
  while (( SECONDS < deadline )); do
    if [[ "$mode" == positive ]]; then
      if grep -Fq '[PASS] ACTUAL_STACK_OVERFLOW_DETECTED' "$dir/serial.log" &&
         grep -Fq '[PANIC] ACTUAL_STACK_OVERFLOW_FAIL_CLOSED' "$dir/serial.log"; then reached=1; break; fi
    else
      if grep -Fq '[LARATIVA KERNEL PANIC] Unhandled CPU exception' "$dir/serial.log"; then reached=1; break; fi
      if grep -Fq '[PASS] ACTUAL_STACK_OVERFLOW_DETECTED' "$dir/serial.log" ||
         grep -Fq '[PANIC] ACTUAL_STACK_OVERFLOW_FAIL_CLOSED' "$dir/serial.log"; then
        kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true
        fail "$label emitted forbidden actual-overflow acceptance marker"
      fi
    fi
    if grep -Eiq 'double fault|triple fault' "$dir/serial.log" "$dir/qemu.log"; then
      kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true
      fail "$label encountered Double Fault/triple fault"
    fi
    kill -0 "$pid" 2>/dev/null || break
    sleep 0.25
  done
  kill "$pid" 2>/dev/null || true
  wait "$pid" 2>/dev/null || true
  sed -i 's/\r$//' "$dir/serial.log"
  (( reached == 1 )) || fail "$label timed out or QEMU exited before expected panic"
  validate_log "$dir/serial.log" "$mode"
  echo PASS > "$dir/verdict.txt"
}

run_vm "$POSITIVE_EFI" positive-1 positive
run_vm "$POSITIVE_EFI" positive-2 positive
run_vm "$POSITIVE_EFI" positive-3 positive
run_vm "$NEGATIVE_OWNER_EFI" negative-other-owner negative-other-owner
run_vm "$NEGATIVE_HIGH_EFI" negative-high-guard negative-high-guard
printf 'PASS\n' > "$OUT/verdict.txt"
echo "PASS: three actual task-stack overflow boots and two non-classifying negative boots."
