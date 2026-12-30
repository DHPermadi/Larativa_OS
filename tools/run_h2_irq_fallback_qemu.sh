#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
RUN_SECONDS="${H2_RUN_SECONDS:-60}"
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
python3 -c 'import socket' || { echo 'ERROR: Python 3 Unix sockets required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_h2_irq_fallback"; mkdir -p "$OUT"; PASS=0
for mode in all keyboard mouse; do
  SRC="$OUT/source_$mode"; rm -rf "$SRC"; mkdir -p "$SRC"
  (cd "$ROOT" && tar --exclude='./build' --exclude='./.git' -cf - .) | (cd "$SRC" && tar -xf -)
  IRQ1=0; IRQ12=0
  case "$mode" in all) IRQ1=1; IRQ12=1 ;; keyboard) IRQ1=1 ;; mouse) IRQ12=1 ;; esac
  (cd "$SRC" && LARATIVA_TEST_IOAPIC_FAIL_IRQ1="$IRQ1" LARATIVA_TEST_IOAPIC_FAIL_IRQ12="$IRQ12" LARATIVA_TEST_H2_IRQ_FALLBACK=1 bash ./build.sh)
  BOOT="$OUT/boot_$mode"; mkdir -p "$BOOT/EFI/BOOT"; cp "$SRC/build/BOOTX64.EFI" "$BOOT/EFI/BOOT/BOOTX64.EFI"
  VARS="$OUT/OVMF_VARS_$mode.fd"; cp "$OVMF_VARS" "$VARS"
  SERIAL="$OUT/$mode.serial.log"; QLOG="$OUT/$mode.qemu.log"; MONITOR="$OUT/$mode.monitor.sock"
  rm -f "$SERIAL" "$QLOG" "$MONITOR"
  timeout --signal=TERM --kill-after=3s "${RUN_SECONDS}s" "$QEMU" \
    -machine q35,accel=tcg -cpu max -smp 1 -m 2048 \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$VARS" \
    -drive if=none,id=esp,format=raw,file="fat:rw:$BOOT" \
    -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
    -display none -serial "file:$SERIAL" -monitor "unix:$MONITOR,server,nowait" \
    -no-reboot -no-shutdown -net none >"$QLOG" 2>&1 &
  QPID=$!
  READY=0
  for _ in $(seq 1 30); do
    if grep -Fq '[GUI] Window manager:' "$SERIAL" 2>/dev/null; then READY=1; break; fi
    if ! kill -0 "$QPID" 2>/dev/null; then break; fi
    sleep 1
  done
  if ! grep -Fq '[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.' "$SERIAL" 2>/dev/null; then
    kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true
    echo "FAIL: H2 $mode 15-second clock accuracy gate marker missing." >&2
    tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
  fi
  if [[ "$READY" -ne 1 ]]; then
    kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true
    echo "FAIL: H2 $mode desktop did not become ready." >&2; tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
  fi
  # Verify that the requested failure injection really happened. A polling
  # marker without these lines could otherwise pass while the IRQ route worked.
  case "$mode" in
    all)
      EXPECTED_MARKERS=("[TEST] Injected I/O APIC route failure for ISA IRQ1." "[TEST] Injected I/O APIC route failure for ISA IRQ12.")
      ;;
    keyboard)
      EXPECTED_MARKERS=("[TEST] Injected I/O APIC route failure for ISA IRQ1.")
      ;;
    mouse)
      EXPECTED_MARKERS=("[TEST] Injected I/O APIC route failure for ISA IRQ12.")
      ;;
  esac
  for marker in "${EXPECTED_MARKERS[@]}"; do
    if ! grep -Fq "$marker" "$SERIAL" 2>/dev/null; then
      kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true
      echo "FAIL: H2 $mode did not confirm injected route failure: $marker" >&2
      tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
    fi
  done
  case "$mode" in
    keyboard)
      if grep -Fq '[TEST] Injected I/O APIC route failure for ISA IRQ12.' "$SERIAL"; then
        kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true
        echo 'FAIL: H2 keyboard-only variant unexpectedly injected IRQ12 failure.' >&2; exit 1
      fi
      ;;
    mouse)
      if grep -Fq '[TEST] Injected I/O APIC route failure for ISA IRQ1.' "$SERIAL"; then
        kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true
        echo 'FAIL: H2 mouse-only variant unexpectedly injected IRQ1 failure.' >&2; exit 1
      fi
      ;;
  esac
  python3 - "$MONITOR" <<'PY'
import socket, sys, time
path=sys.argv[1]
client=socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
for _ in range(100):
    try:
        client.connect(path)
        break
    except OSError:
        time.sleep(0.05)
else:
    raise SystemExit('could not connect to QEMU monitor')
client.settimeout(1.0)
try:
    client.recv(4096)
except OSError:
    pass
client.sendall(b'sendkey f3\n')
time.sleep(0.25)
client.close()
PY
  GOT=0
  for _ in $(seq 1 10); do
    if grep -Fq '[PASS] H2 desktop received F3 through PS/2 polling fallback.' "$SERIAL"; then GOT=1; break; fi
    sleep 1
  done
  kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true
  if [[ "$GOT" -ne 1 ]]; then
    echo "FAIL: H2 $mode F3 fallback delivery marker missing." >&2; tail -160 "$SERIAL" >&2 || true; cat "$QLOG" >&2 || true; exit 1
  fi
  if grep -Eiq '\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[SCHED-FAULT\]' "$SERIAL"; then
    echo "FAIL: H2 $mode log contains kernel-fault marker." >&2; tail -160 "$SERIAL" >&2 || true; exit 1
  fi
  echo "PASS: H2 $mode IRQ route failure still delivered F3 through polling."
  PASS=$((PASS + 1))
done
[[ "$PASS" -eq 3 ]]
echo 'PASS: H2 all/keyboard-only/mouse-only IRQ failure fallback variants completed.'
