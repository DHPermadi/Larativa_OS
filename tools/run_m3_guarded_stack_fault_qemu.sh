#!/usr/bin/env bash
set -Eeuo pipefail
POSITIVE_EFI="$1"; NEGATIVE_EFI="$2"; OVMF_CODE="$3"; OVMF_VARS="$4"; OUT="$5"
QEMU=qemu-system-x86_64
RUN_SECONDS=120
mkdir -p "$OUT"
fail() { echo "FAIL: $*" >&2; exit 1; }
command -v "$QEMU" >/dev/null 2>&1 || fail "QEMU missing"
[[ -s "$POSITIVE_EFI" && -s "$NEGATIVE_EFI" && -s "$OVMF_CODE" && -s "$OVMF_VARS" ]] || fail "EFI/OVMF input missing"
sha256sum "$POSITIVE_EFI" "$NEGATIVE_EFI" "$OVMF_CODE" "$OVMF_VARS" > "$OUT/input-sha256.txt"
printf 'qemu=%s\n' "$("$QEMU" --version | head -1)" > "$OUT/runtime-config.txt"
printf 'machine=q35,accel=tcg\ncpu=max\nsmp=1\nram_mib=2048\nrun_timeout_seconds=%s\n' "$RUN_SECONDS" >> "$OUT/runtime-config.txt"
printf 'ovmf_code_sha256=%s\novmf_vars_template_sha256=%s\n' "$(sha256sum "$OVMF_CODE" | awk '{print $1}')" "$(sha256sum "$OVMF_VARS" | awk '{print $1}')" >> "$OUT/runtime-config.txt"

validate_positive() {
  local dir="$1"
  local serial="$dir/serial.log"
  local low_line high_line rec_line clean_line final_line
  low_line="$(grep -F '[PASS] M3_GUARDED_STACK_LOW_FAULT ' "$serial")"
  high_line="$(grep -F '[PASS] M3_GUARDED_STACK_HIGH_FAULT ' "$serial")"
  rec_line="$(grep -F '[PASS] M3_GUARDED_STACK_RECOVERY ' "$serial")"
  clean_line="$(grep -F '[PASS] M3_GUARDED_STACK_CLEANUP ' "$serial")"
  final_line="$(grep -F '[PASS] M3_GUARDED_STACK_ACCEPTANCE ' "$serial")"
  [[ "$(grep -Fc '[PASS] M3_GUARDED_STACK_LOW_FAULT ' "$serial")" -eq 1 ]] || fail "$dir low marker count"
  [[ "$(grep -Fc '[PASS] M3_GUARDED_STACK_HIGH_FAULT ' "$serial")" -eq 1 ]] || fail "$dir high marker count"
  [[ "$(grep -Fc '[PASS] M3_GUARDED_STACK_RECOVERY ' "$serial")" -eq 1 ]] || fail "$dir recovery marker count"
  [[ "$(grep -Fc '[PASS] M3_GUARDED_STACK_CLEANUP ' "$serial")" -eq 1 ]] || fail "$dir cleanup marker count"
  [[ "$(grep -Fc '[PASS] M3_GUARDED_STACK_ACCEPTANCE ' "$serial")" -eq 1 ]] || fail "$dir final marker count"
  local lnum hnum rnum cnum fnum
  lnum="$(grep -nF '[PASS] M3_GUARDED_STACK_LOW_FAULT ' "$serial" | cut -d: -f1)"
  hnum="$(grep -nF '[PASS] M3_GUARDED_STACK_HIGH_FAULT ' "$serial" | cut -d: -f1)"
  rnum="$(grep -nF '[PASS] M3_GUARDED_STACK_RECOVERY ' "$serial" | cut -d: -f1)"
  cnum="$(grep -nF '[PASS] M3_GUARDED_STACK_CLEANUP ' "$serial" | cut -d: -f1)"
  fnum="$(grep -nF '[PASS] M3_GUARDED_STACK_ACCEPTANCE ' "$serial" | cut -d: -f1)"
  (( lnum < hnum && hnum < rnum && rnum < cnum && cnum < fnum )) || fail "$dir marker order invalid"
  [[ "$low_line" =~ cr2=0x[0-9a-fA-F]+[[:space:]]error=0$ ]] || fail "$dir low CR2/error marker malformed"
  [[ "$high_line" =~ cr2=0x[0-9a-fA-F]+[[:space:]]error=0$ ]] || fail "$dir high CR2/error marker malformed"
  [[ "$rec_line" == *"low=1 high=1 unexpected=0"* ]] || fail "$dir recovery summary malformed"
  [[ "$final_line" == *"low=1 high=1 recovery=1 cleanup=1"* ]] || fail "$dir acceptance summary malformed"
  local free_before free_create free_destroy persistent
  free_before="$(sed -E 's/.*free_before=([0-9]+).*/\1/' <<<"$clean_line")"
  free_create="$(sed -E 's/.*free_after_create=([0-9]+).*/\1/' <<<"$clean_line")"
  free_destroy="$(sed -E 's/.*free_after_destroy=([0-9]+).*/\1/' <<<"$clean_line")"
  persistent="$(sed -E 's/.*persistent_page_table_bytes=([0-9]+).*/\1/' <<<"$clean_line")"
  [[ "$free_before" =~ ^[0-9]+$ && "$free_create" =~ ^[0-9]+$ && "$free_destroy" =~ ^[0-9]+$ && "$persistent" =~ ^[0-9]+$ ]] || fail "$dir malformed accounting marker"
  (( free_before - free_create >= 8192 )) || fail "$dir create delta below 8192"
  (( free_destroy - free_create >= 8192 )) || fail "$dir destroy delta below 8192"
  (( free_before - free_destroy == persistent )) || fail "$dir persistent page-table accounting mismatch"
  grep -Fq '[PASS] Memory subsystem self-tests completed.' "$serial" || fail "$dir memory self-test health marker missing"
  grep -Fq '[READY] M2 Kernel Core + M3 Memory Management active.' "$serial" || fail "$dir M2/M3 READY missing"
  grep -Fq '[READY] APIC + periodic timer + round-robin scheduler + per-task IPC prepared.' "$serial" || fail "$dir scheduler READY missing"
  grep -Fq '[READY] M8 native framebuffer desktop and local browser shell initialized.' "$serial" || fail "$dir M8 desktop READY missing"
  if grep -Eiq '\[LARATIVA KERNEL PANIC\]|double fault|triple fault' "$serial"; then fail "$dir panic/double/triple fault marker"; fi
  echo "free_before=$free_before free_after_create=$free_create free_after_destroy=$free_destroy persistent_page_table_bytes=$persistent" > "$dir/accounting.txt"
  grep -E 'M3_GUARDED_STACK_(LOW|HIGH)_FAULT' "$serial" >> "$dir/accounting.txt"
}

run_vm() {
  local efi="$1" label="$2" mode="$3"
  local dir="$OUT/$label"
  mkdir -p "$dir/boot/EFI/BOOT"
  cp "$efi" "$dir/boot/EFI/BOOT/BOOTX64.EFI"
  cp "$OVMF_VARS" "$dir/OVMF_VARS.fd"
  sha256sum "$dir/OVMF_VARS.fd" > "$dir/ovmf-vars.sha256"
  : > "$dir/serial.log"; : > "$dir/qemu.log"
  printf 'mode=%s\ntimeout_seconds=%s\n' "$mode" "$RUN_SECONDS" > "$dir/config.txt"
  "$QEMU" -machine q35,accel=tcg -cpu max -smp 1 -m 2048 -vga std \
    -drive "if=pflash,format=raw,readonly=on,file=$OVMF_CODE" \
    -drive "if=pflash,format=raw,file=$dir/OVMF_VARS.fd" \
    -drive "if=none,id=esp,format=raw,file=fat:rw:$dir/boot" \
    -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
    -display none -serial "file:$dir/serial.log" -monitor none -no-reboot -no-shutdown -net none >"$dir/qemu.log" 2>&1 &
  local pid=$! deadline=$((SECONDS + RUN_SECONDS)) success=0
  while (( SECONDS < deadline )); do
    if [[ "$mode" == positive ]]; then
      if grep -Fq '[PASS] M3_GUARDED_STACK_ACCEPTANCE low=1 high=1 recovery=1 cleanup=1' "$dir/serial.log" &&
         grep -Fq '[READY] M8 native framebuffer desktop and local browser shell initialized.' "$dir/serial.log"; then success=1; break; fi
      if grep -Eiq '\[LARATIVA KERNEL PANIC\]|double fault|triple fault' "$dir/serial.log"; then
        kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true
        fail "$label unexpected panic/double/triple fault"
      fi
    else
      if grep -Fq '[LARATIVA KERNEL PANIC] Unhandled CPU exception' "$dir/serial.log"; then success=1; break; fi
      if grep -Fq '[PASS] M3_GUARDED_STACK_LOW_FAULT' "$dir/serial.log" ||
         grep -Fq '[PASS] M3_GUARDED_STACK_ACCEPTANCE' "$dir/serial.log"; then
        kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true
        fail "negative boot unexpectedly accepted mismatched CR2"
      fi
      if grep -Eiq 'double fault|triple fault' "$dir/serial.log"; then
        kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true
        fail "negative boot double/triple fault instead of existing panic path"
      fi
    fi
    kill -0 "$pid" 2>/dev/null || break
    sleep 0.25
  done
  if (( success == 0 )); then
    kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true
    fail "$label timed out or QEMU exited before required verdict"
  fi
  kill "$pid" 2>/dev/null || true
  wait "$pid" 2>/dev/null || true
  # UEFI serial output is CRLF; normalize before strict marker/accounting parsing.
  sed -i 's/\r$//' "$dir/serial.log"
  if [[ "$mode" == positive ]]; then
    validate_positive "$dir"
  else
    grep -Fq 'vector    = 14' "$dir/serial.log" || fail "negative panic did not report Page Fault vector"
    grep -Fq 'error     = 0x0000000000000000' "$dir/serial.log" || fail "negative panic error code mismatch"
    grep -Fq 'cause     = GUARDED STACK PAGE HIT' "$dir/serial.log" || fail "negative CR2 did not classify as guard-page hit"
    local expected_cr2 probe_cr2 probe_rip panic_cr2 panic_rip
    expected_cr2="$(sed -nE 's/.*expected_cr2=(0x[0-9a-fA-F]+).*/\1/p' "$dir/serial.log")"
    probe_cr2="$(sed -nE 's/.*probe_cr2=(0x[0-9a-fA-F]+).*/\1/p' "$dir/serial.log")"
    probe_rip="$(sed -nE 's/.*probe_rip=(0x[0-9a-fA-F]+).*/\1/p' "$dir/serial.log")"
    panic_cr2="$(sed -nE 's/.*CR2       = (0x[0-9a-fA-F]+).*/\1/p' "$dir/serial.log")"
    panic_rip="$(sed -nE 's/.*RIP       = (0x[0-9a-fA-F]+).*/\1/p' "$dir/serial.log")"
    [[ -n "$expected_cr2" && -n "$probe_cr2" && -n "$probe_rip" ]] || fail "negative expected/probe addresses missing"
    [[ "$probe_cr2" != "$expected_cr2" && "$panic_cr2" == "$probe_cr2" && "$panic_rip" == "$probe_rip" ]] || fail "negative fault was not the exact low_guard+16 probe with unchanged RIP"
    ! grep -Fq '[PASS] M3_GUARDED_STACK_LOW_FAULT' "$dir/serial.log" || fail "negative boot emitted LOW_FAULT marker"
    ! grep -Fq '[PASS] M3_GUARDED_STACK_ACCEPTANCE' "$dir/serial.log" || fail "negative boot emitted ACCEPTANCE marker"
  fi
  echo PASS > "$dir/verdict.txt"
}
for i in 1 2 3; do run_vm "$POSITIVE_EFI" "positive-$i" positive; done
run_vm "$NEGATIVE_EFI" negative-cr2-mismatch negative
printf 'PASS\n' > "$OUT/verdict.txt"
echo "PASS: three independent positive guarded-page boots and one expected-panic negative boot."
