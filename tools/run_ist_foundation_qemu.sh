#!/usr/bin/env bash
set -Eeuo pipefail
POSITIVE_EFI="$1"; NEGATIVE_EFI="$2"; OVMF_CODE="$3"; OVMF_VARS="$4"; OUT="$5"
QEMU=qemu-system-x86_64
RUN_SECONDS=120
mkdir -p "$OUT"
fail() { echo "FAIL: $*" >&2; exit 1; }
command -v "$QEMU" >/dev/null 2>&1 || fail "QEMU missing"
[[ -s "$POSITIVE_EFI" && -s "$NEGATIVE_EFI" && -s "$OVMF_CODE" && -s "$OVMF_VARS" ]] || fail "EFI/OVMF input missing"
printf 'qemu=%s\n' "$("$QEMU" --version | head -1)" > "$OUT/runtime-config.txt"
printf 'machine=q35,accel=tcg\ncpu=max\nsmp=1\nram_mib=2048\nrun_timeout_seconds=%s\n' "$RUN_SECONDS" >> "$OUT/runtime-config.txt"
printf 'ovmf_code_sha256=%s\novmf_vars_template_sha256=%s\n' "$(sha256sum "$OVMF_CODE" | awk '{print $1}')" "$(sha256sum "$OVMF_VARS" | awk '{print $1}')" >> "$OUT/runtime-config.txt"
sha256sum "$POSITIVE_EFI" "$NEGATIVE_EFI" "$OVMF_CODE" "$OVMF_VARS" > "$OUT/input-sha256.txt"

validate_positive() {
  local dir="$1" serial="$1/serial.log" marker line
  for marker in \
    '[PASS] IST_FOUNDATION_CONFIG pf_ist=4 df_ist=1 pf_pages=4 df_pages=4' \
    '[PASS] IST_FOUNDATION_ACCOUNTING df_tag=1 pf_tag=1 df_pages=4 pf_pages=4 df_guards=2 pf_guards=2 retained=1' \
    '[PASS] IST_FOUNDATION_PF_SWITCH ' \
    '[PASS] IST_FOUNDATION_RECOVERY recovery=1 unexpected=0' \
    '[PASS] IST_FOUNDATION_ACCEPTANCE pf_ist=1 df_config=1 recovery=1 retained=1' \
    '[PASS] M3_GUARDED_STACK_ACCEPTANCE low=1 high=1 recovery=1 cleanup=1' \
    '[READY] APIC + periodic timer + round-robin scheduler + per-task IPC prepared.' \
    '[READY] M8 native framebuffer desktop and local browser shell initialized.'; do
    grep -Fq "$marker" "$serial" || fail "$dir missing marker: $marker"
  done
  for marker in IST_FOUNDATION_CONFIG IST_FOUNDATION_ACCOUNTING IST_FOUNDATION_PF_SWITCH IST_FOUNDATION_RECOVERY IST_FOUNDATION_ACCEPTANCE; do
    [[ "$(grep -Fc "[PASS] $marker" "$serial")" -eq 1 ]] || fail "$dir marker count invalid: $marker"
  done
  line="$(grep -F '[PASS] IST_FOUNDATION_PF_SWITCH ' "$serial")"
  python3 - "$line" <<'PY'
import re, sys
line = sys.argv[1]
def value(name):
    match = re.search(r"(?:^| )" + re.escape(name) + r"=(0x[0-9a-fA-F]+)", line)
    if not match:
        raise SystemExit("FAIL: missing " + name)
    return int(match.group(1), 16)
handler = value("handler_rsp")
base = value("pf_stack_base")
top = value("pf_stack_top")
saved = value("saved_rsp")
if not (base <= handler < top):
    raise SystemExit(f"FAIL: handler RSP {handler:#x} is outside IST4 [{base:#x},{top:#x})")
if base <= saved < top:
    raise SystemExit(f"FAIL: saved RSP {saved:#x} unexpectedly inside IST4 [{base:#x},{top:#x})")
print(f"PASS: handler RSP {handler:#x} inside IST4; saved RSP {saved:#x} outside")
PY
  grep -Fq '[PASS] M3_GUARDED_STACK_LOW_FAULT ' "$serial" || fail "$dir M3 low-guard regression missing"
  grep -Fq '[PASS] M3_GUARDED_STACK_HIGH_FAULT ' "$serial" || fail "$dir M3 high-guard regression missing"
  ! grep -Eiq '\[LARATIVA KERNEL PANIC\]|double fault|triple fault' "$serial" || fail "$dir unexpected panic/double/triple fault"
  {
    echo 'df_tag=ist-double-fault active=1 pages=4 low_guard=unmapped high_guard=unmapped retained=1'
    echo 'pf_tag=ist-page-fault active=1 pages=4 low_guard=unmapped high_guard=unmapped retained=1'
    grep -F '[PASS] IST_FOUNDATION_ACCOUNTING ' "$serial"
    grep -F '[PASS] IST_FOUNDATION_PF_SWITCH ' "$serial"
  } > "$dir/ist-accounting.txt"
  echo PASS > "$dir/verdict.txt"
}

validate_negative() {
  local dir="$1" serial="$1/serial.log"
  grep -Fq '[PASS] IST_FOUNDATION_CONFIG pf_ist=4 df_ist=1 pf_pages=4 df_pages=4' "$serial" || fail "$dir IST setup missing before negative probe"
  grep -Fq '[PASS] M3_GUARDED_STACK_ACCEPTANCE low=1 high=1 recovery=1 cleanup=1' "$serial" || fail "$dir M3 regression did not complete"
  grep -Fq '[INFO] IST_FOUNDATION_NEGATIVE expected_cr2=' "$serial" || fail "$dir expected-CR2 mismatch intent missing"
  grep -Fq '[LARATIVA KERNEL PANIC] Unhandled CPU exception' "$serial" || fail "$dir existing panic path not reached"
  grep -Fq '  vector    = 14' "$serial" || fail "$dir panic vector not Page Fault"
  grep -Fq '  error     = 0x0000000000000000' "$serial" || fail "$dir Page Fault error code mismatch"
  ! grep -Fq '[PASS] IST_FOUNDATION_PF_SWITCH ' "$serial" || fail "$dir mismatched CR2 incorrectly accepted"
  ! grep -Fq '[PASS] IST_FOUNDATION_RECOVERY ' "$serial" || fail "$dir mismatched CR2 incorrectly recovered"
  ! grep -Fq '[PASS] IST_FOUNDATION_ACCEPTANCE ' "$serial" || fail "$dir negative run emitted acceptance marker"
  ! grep -Eiq 'double fault|triple fault' "$serial" || fail "$dir did not reach existing panic path cleanly"
  local expected probe probe_rip panic_cr2 panic_rip
  expected="$(sed -nE 's/.*expected_cr2=(0x[0-9a-fA-F]+).*/\1/p' "$serial" | head -1)"
  probe="$(sed -nE 's/.*probe_cr2=(0x[0-9a-fA-F]+).*/\1/p' "$serial" | head -1)"
  probe_rip="$(sed -nE 's/.*probe_rip=(0x[0-9a-fA-F]+).*/\1/p' "$serial" | head -1)"
  panic_cr2="$(sed -nE 's/.*CR2       = (0x[0-9a-fA-F]+).*/\1/p' "$serial" | tail -1)"
  panic_rip="$(sed -nE 's/.*RIP       = (0x[0-9a-fA-F]+).*/\1/p' "$serial" | tail -1)"
  [[ -n "$expected" && -n "$probe" && -n "$probe_rip" ]] || fail "$dir expected/probe fault values missing"
  [[ "$expected" != "$probe" && "$panic_cr2" == "$probe" && "$panic_rip" == "$probe_rip" ]] || fail "$dir panic does not match exact CR2-mismatch probe"
  {
    echo "expected_cr2=$expected"
    echo "probe_cr2=$probe"
    echo "probe_rip=$probe_rip"
    echo "panic_cr2=$panic_cr2"
    echo "panic_rip=$panic_rip"
    echo 'outcome=expected Page Fault panic; no recovery or acceptance'
  } > "$dir/negative-evidence.txt"
  echo PASS > "$dir/verdict.txt"
}

run_vm() {
  local efi="$1" label="$2" mode="$3"
  local dir="$OUT/$label"
  mkdir -p "$dir/boot/EFI/BOOT"
  cp "$efi" "$dir/boot/EFI/BOOT/BOOTX64.EFI"
  cp "$OVMF_VARS" "$dir/OVMF_VARS.fd"
  sha256sum "$efi" "$dir/OVMF_VARS.fd" > "$dir/input-sha256.txt"
  printf 'mode=%s\ntimeout_seconds=%s\nmachine=q35\naccel=tcg\ncpu=max\nsmp=1\nram_mib=2048\n' "$mode" "$RUN_SECONDS" > "$dir/config.txt"
  : > "$dir/serial.log"; : > "$dir/qemu.log"
  "$QEMU" -machine q35,accel=tcg -cpu max -smp 1 -m 2048 -vga std \
    -drive "if=pflash,format=raw,readonly=on,file=$OVMF_CODE" \
    -drive "if=pflash,format=raw,file=$dir/OVMF_VARS.fd" \
    -drive "if=none,id=esp,format=raw,file=fat:rw:$dir/boot" \
    -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
    -display none -serial "file:$dir/serial.log" -monitor none -no-reboot -no-shutdown -net none >"$dir/qemu.log" 2>&1 &
  local pid=$! deadline=$((SECONDS + RUN_SECONDS)) reached=0
  while (( SECONDS < deadline )); do
    if [[ "$mode" == positive ]]; then
      if grep -Fq '[PASS] IST_FOUNDATION_ACCEPTANCE pf_ist=1 df_config=1 recovery=1 retained=1' "$dir/serial.log" &&
         grep -Fq '[READY] APIC + periodic timer + round-robin scheduler + per-task IPC prepared.' "$dir/serial.log" &&
         grep -Fq '[READY] M8 native framebuffer desktop and local browser shell initialized.' "$dir/serial.log"; then reached=1; break; fi
      if grep -Eiq '\[LARATIVA KERNEL PANIC\]|double fault|triple fault' "$dir/serial.log"; then
        kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fail "$label unexpected panic/double/triple fault"
      fi
    else
      if grep -Fq '[LARATIVA KERNEL PANIC] Unhandled CPU exception' "$dir/serial.log"; then reached=1; break; fi
      if grep -Fq '[PASS] IST_FOUNDATION_RECOVERY ' "$dir/serial.log" ||
         grep -Fq '[PASS] IST_FOUNDATION_ACCEPTANCE ' "$dir/serial.log"; then
        kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fail "$label mismatched CR2 was recovered"
      fi
      if grep -Eiq 'double fault|triple fault' "$dir/serial.log"; then
        kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fail "$label double/triple fault instead of expected panic"
      fi
    fi
    kill -0 "$pid" 2>/dev/null || break
    sleep 0.25
  done
  kill "$pid" 2>/dev/null || true
  wait "$pid" 2>/dev/null || true
  sed -i 's/\r$//' "$dir/serial.log"
  (( reached == 1 )) || fail "$label timed out or QEMU exited before required verdict"
  if [[ "$mode" == positive ]]; then validate_positive "$dir"; else validate_negative "$dir"; fi
}

for i in 1 2 3; do run_vm "$POSITIVE_EFI" "positive-$i" positive; done
run_vm "$NEGATIVE_EFI" "negative-cr2-mismatch" negative
printf 'PASS\n' > "$OUT/verdict.txt"
echo 'PASS: three independent positive IST boots and one expected-panic CR2 mismatch boot.'
