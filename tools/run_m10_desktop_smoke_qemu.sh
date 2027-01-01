#!/usr/bin/env bash
set -Eeuo pipefail
EFI="$1"; OVMF_CODE="$2"; OVMF_VARS="$3"; OUT="$4"
QEMU="qemu-system-x86_64"; RUN_SECONDS=90
mkdir -p "$OUT" "$OUT/boot/EFI/BOOT"
cp "$EFI" "$OUT/boot/EFI/BOOT/BOOTX64.EFI"; cp "$OVMF_VARS" "$OUT/OVMF_VARS.fd"
SERIAL="$OUT/serial.log"; QLOG="$OUT/qemu.log"; SOCK="/tmp/larativa-m10-desktop-hmp.sock"
RAW="$OUT/desktop.ppm"; PNG="$OUT/desktop.png"
printf 'NOT RUN\n' > "$OUT/verdict.txt"; : > "$SERIAL"; : > "$QLOG"; rm -f "$SOCK" "$RAW" "$PNG"
fail() {
  printf 'FAIL\n' > "$OUT/verdict.txt"; echo "failure=$1" > "$OUT/result.txt"; echo "FAIL: $1" >&2
  [[ ! -s "$SERIAL" ]] || tail -120 "$SERIAL" >&2; [[ ! -s "$QLOG" ]] || tail -80 "$QLOG" >&2; exit 1
}
sha256sum "$EFI" > "$OUT/efi-sha256.txt"
"$QEMU" -machine q35,accel=tcg -cpu max -smp 1 -m 2048 -vga std \
  -drive "if=pflash,format=raw,readonly=on,file=$OVMF_CODE" \
  -drive "if=pflash,format=raw,file=$OUT/OVMF_VARS.fd" \
  -drive "if=none,id=esp,format=raw,file=fat:rw:$OUT/boot" \
  -device qemu-xhci,id=xhci -device usb-storage,drive=esp,bootindex=1 \
  -display none -serial "file:$SERIAL" -monitor "unix:$SOCK,server=on,wait=off" \
  -no-reboot -no-shutdown -net none >"$QLOG" 2>&1 &
QEMU_PID=$!
cleanup() {
  kill -TERM "$QEMU_PID" 2>/dev/null || true
  for _ in $(seq 1 30); do kill -0 "$QEMU_PID" 2>/dev/null || break; sleep 0.1; done
  kill -KILL "$QEMU_PID" 2>/dev/null || true; wait "$QEMU_PID" 2>/dev/null || true
}
trap cleanup EXIT
deadline=$((SECONDS + RUN_SECONDS))
while (( SECONDS < deadline )); do
  if grep -Fq '[GUI] GOP framebuffer mapped; native desktop compositor initialized.' "$SERIAL" &&
     grep -Fq '[READY] M8 native framebuffer desktop and local browser shell initialized.' "$SERIAL"; then break; fi
  kill -0 "$QEMU_PID" 2>/dev/null || fail "QEMU exited before GOP desktop readiness"
  if grep -Eiq '\[LARATIVA KERNEL PANIC\]|double fault|triple fault|\[EXCEPTION\]' "$SERIAL"; then fail "kernel exception during desktop smoke"; fi
  sleep 0.25
done
grep -Fq '[GUI] GOP framebuffer mapped; native desktop compositor initialized.' "$SERIAL" || fail "GOP initialization marker missing"
grep -Fq '[READY] M8 native framebuffer desktop and local browser shell initialized.' "$SERIAL" || fail "desktop compositor readiness marker missing"
grep -Fq '[READY] APIC + periodic timer + round-robin scheduler + per-task IPC prepared.' "$SERIAL" || fail "scheduler readiness marker missing"
python3 - "$SOCK" "$RAW" "$PNG" <<'PY'
import pathlib, socket, sys, time
from PIL import Image
sock_path, raw_path, png_path = map(pathlib.Path, sys.argv[1:])
sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
deadline = time.monotonic() + 20
last = None
while time.monotonic() < deadline:
    try: sock.connect(str(sock_path)); break
    except OSError as exc: last = exc; time.sleep(0.2)
else: raise SystemExit(f"HMP socket unavailable: {last}")
sock.settimeout(5)
data = bytearray()
while b"(qemu)" not in data[-128:]:
    chunk = sock.recv(65536)
    if not chunk: break
    data.extend(chunk)
sock.sendall(f"screendump {raw_path}\n".encode())
data.clear(); deadline = time.monotonic() + 15
while time.monotonic() < deadline and b"(qemu)" not in data[-128:]:
    try: chunk = sock.recv(65536)
    except socket.timeout: break
    if not chunk: break
    data.extend(chunk)
sock.close()
if not raw_path.is_file() or raw_path.stat().st_size < 1000: raise SystemExit("QEMU did not produce a framebuffer screenshot")
with Image.open(raw_path) as source:
    image = source.convert("RGB")
    if image.width < 340 or image.height < 260: raise SystemExit(f"desktop resolution too small: {image.size}")
    colors = image.getcolors(maxcolors=1_000_000)
    if colors is None or len(colors) < 32: raise SystemExit("desktop screenshot is blank or has too few colors")
    image.save(png_path, "PNG")
raw_path.unlink()
print(f"PASS screenshot {image.width}x{image.height} distinct_colors={len(colors)}")
PY
printf 'PASS\n' > "$OUT/verdict.txt"
{
  echo 'verdict=PASS'; echo 'desktop=GOP framebuffer and native desktop shell ready'; echo "screenshot=$PNG"
  sha256sum "$PNG"; echo 'qemu_accelerator=tcg'; echo 'scope=QEMU/OVMF only'
} > "$OUT/result.txt"
echo "PASS: M10 desktop QEMU/OVMF smoke."
