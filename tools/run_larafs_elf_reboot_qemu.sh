#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="${QEMU:-qemu-system-x86_64}"
BOOT_TIMEOUT="${LARAFS_ELF_BOOT_TIMEOUT_SECONDS:-75}"
SUPPLIED_EFI="${LARAFS_ELF_REBOOT_EFI:-}"
SUPPLIED_EFI_VARIABLE="build.sh"
if [[ -n "$SUPPLIED_EFI" ]]; then
  SUPPLIED_EFI_VARIABLE="LARAFS_ELF_REBOOT_EFI"
fi
if ! SOURCE_COMMIT="$(git -C "$ROOT" rev-parse --verify HEAD 2>/dev/null)"; then
  echo 'ERROR: cannot identify source commit; run this gate from a Git checkout with a valid HEAD.' >&2
  exit 2
fi
if [[ ! "$SOURCE_COMMIT" =~ ^[0-9a-f]{40,64}$ ]]; then
  echo "ERROR: invalid source commit identity: $SOURCE_COMMIT" >&2
  exit 2
fi
if ! SOURCE_STATUS="$(git -C "$ROOT" status --porcelain 2>/dev/null)"; then
  echo 'ERROR: unable to inspect Git working-tree status; refusing to run an unidentified source tree.' >&2
  exit 2
fi
if [[ -n "$SOURCE_STATUS" ]]; then
  echo 'ERROR: working tree is not clean; commit or discard source changes before this acceptance gate.' >&2
  printf '%s\n' "$SOURCE_STATUS" >&2
  exit 2
fi
if ! command -v "$QEMU" >/dev/null 2>&1; then echo "ERROR: $QEMU is not installed or not in PATH." >&2; exit 2; fi
find_first() { for candidate in "$@"; do if [[ -n "$candidate" && -f "$candidate" ]]; then printf '%s\n' "$candidate"; return 0; fi; done; return 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then OVMF_CODE="$(find_first /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd)" || { echo 'ERROR: OVMF_CODE not found.' >&2; exit 2; }; fi
if [[ -z "$OVMF_VARS" ]]; then OVMF_VARS="$(find_first /usr/share/OVMF/OVMF_VARS.fd /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/edk2/ovmf/OVMF_VARS.fd /usr/share/edk2/x64/OVMF_VARS.fd)" || { echo 'ERROR: OVMF_VARS not found.' >&2; exit 2; }; fi
command -v timeout >/dev/null 2>&1 || { echo 'ERROR: GNU timeout is required.' >&2; exit 2; }
command -v sha256sum >/dev/null 2>&1 || { echo 'ERROR: sha256sum is required.' >&2; exit 2; }
OUT="$ROOT/build/qemu_larafs_elf_reboot"; mkdir -p "$OUT"
IMAGE="$OUT/larafs-elf-persistent-test.img"
FIXTURE="$OUT/ELF_SMOKE_IMAGE.ELF"
BOOT="$OUT/boot"; mkdir -p "$BOOT/EFI/BOOT"

if [[ -n "$SUPPLIED_EFI" ]]; then
  [[ -f "$SUPPLIED_EFI" && -s "$SUPPLIED_EFI" ]] || { echo "ERROR: $SUPPLIED_EFI_VARIABLE does not exist or is empty: $SUPPLIED_EFI" >&2; exit 2; }
  # Generate the fixture from the checked-out source without rebuilding/replacing the supplied EFI.
  python3 "$ROOT/tools/generate_elf_smoke_image.py" --binary-output "$FIXTURE"
  EFI_SOURCE="$SUPPLIED_EFI"
  echo "Using supplied LaraFS ELF reboot EFI candidate: $EFI_SOURCE"
else
  LARATIVA_ELF_LOADER_SMOKE=1 LARATIVA_LARAFS_ELF_REBOOT_TEST=1 bash "$ROOT/build.sh"
  [[ -s "$ROOT/build/ELF_SMOKE_IMAGE.ELF" ]] || { echo 'ERROR: generated ELF fixture is missing.' >&2; exit 1; }
  cp "$ROOT/build/ELF_SMOKE_IMAGE.ELF" "$FIXTURE"
  EFI_SOURCE="$ROOT/build/BOOTX64.EFI"
  echo 'Using freshly built LaraFS ELF reboot EFI candidate.'
fi
[[ -s "$FIXTURE" ]] || { echo 'ERROR: generated ELF fixture is missing.' >&2; exit 1; }
cp "$EFI_SOURCE" "$BOOT/EFI/BOOT/BOOTX64.EFI"
EFI_SHA256="$(sha256sum "$BOOT/EFI/BOOT/BOOTX64.EFI" | awk '{print $1}')"
FIXTURE_SHA256="$(sha256sum "$FIXTURE" | awk '{print $1}')"
echo "efi_source=$EFI_SOURCE"
echo "efi_sha256=$EFI_SHA256"
echo "fixture_sha256=$FIXTURE_SHA256"
echo "efi_source_variable=$SUPPLIED_EFI_VARIABLE"

python3 "$ROOT/tools/mk_larafs_image.py" --output "$IMAGE" --size-mib 32 --elf-file "$FIXTURE"
BEFORE_BOOT1="$OUT/disk.before-boot1.img"
AFTER_BOOT1="$OUT/disk.after-boot1-before-boot2.img"
AFTER_BOOT2="$OUT/disk.after-boot2.img"
cp "$IMAGE" "$BEFORE_BOOT1"
sha256sum "$BOOT/EFI/BOOT/BOOTX64.EFI" "$FIXTURE" "$BEFORE_BOOT1" > "$OUT/SHA256SUMS_BEFORE_BOOT1.txt"
DISK_SHA256_BEFORE_BOOT1="$(sha256sum "$BEFORE_BOOT1" | awk '{print $1}')"
echo "disk_sha256_before_boot1=$DISK_SHA256_BEFORE_BOOT1"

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
  if grep -Eq '\[(PANIC|FATAL|ELF-VFS-FAULT)\]' "$serial"; then
    echo "FAIL: fatal/panic/buffer-fault marker found during $phase boot." >&2
    tail -180 "$serial" >&2 || true; return 1
  fi
  echo "PASS: LaraFS ELF $phase boot marker observed."
}

run_boot first '[TEST] LARAFS ELF fixture written, flushed and read back; reboot VM with the same disposable disk.'
if grep -Fq '[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.' "$OUT/first.serial.log"; then
  echo 'FAIL: ELF process executed during first-boot persistence phase.' >&2; exit 1
fi
cp "$IMAGE" "$AFTER_BOOT1"
sha256sum "$AFTER_BOOT1" > "$OUT/SHA256SUMS_BETWEEN_BOOTS.txt"
DISK_SHA256_AFTER_BOOT1="$(awk '{print $1}' "$OUT/SHA256SUMS_BETWEEN_BOOTS.txt")"
echo "disk_sha256_after_boot1_before_boot2=$DISK_SHA256_AFTER_BOOT1"

run_boot second '[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.'
grep -Fq '[TEST] LARAFS ELF fixture survived a separate UEFI boot; next stage will load it through VFS.' "$OUT/second.serial.log"
grep -Fq '[TEST] Static PIC ELF64 process scheduled from LaraFS after reboot.' "$OUT/second.serial.log"
grep -Fq '[ELF-VFS] Temporary file buffer released after process image ownership transfer.' "$OUT/second.serial.log"
grep -Fq '[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.' "$OUT/second.serial.log"
cp "$IMAGE" "$AFTER_BOOT2"
sha256sum "$AFTER_BOOT2" > "$OUT/SHA256SUMS_AFTER_BOOT2.txt"
DISK_SHA256_AFTER_BOOT2="$(awk '{print $1}' "$OUT/SHA256SUMS_AFTER_BOOT2.txt")"
echo "disk_sha256_after_boot2=$DISK_SHA256_AFTER_BOOT2"

python3 "$ROOT/tools/verify_larafs_elf_disk.py" \
  --before-boot1 "$BEFORE_BOOT1" \
  --after-boot1 "$AFTER_BOOT1" \
  --after-boot2 "$AFTER_BOOT2" \
  --fixture "$FIXTURE" \
  --manifest "$OUT/DISK_PERSISTENCE_HASHES.txt"
cat "$OUT/DISK_PERSISTENCE_HASHES.txt"
cp "$OUT/DISK_PERSISTENCE_HASHES.txt" "$OUT/SHA256SUMS_DISK_BETWEEN_BOOTS.txt"
cat "$OUT/first.serial.log" "$OUT/second.serial.log" > "$OUT/COMBINED_SERIAL.log"
cat > "$OUT/RUN_IDENTITY.txt" <<EOF
source_commit=$SOURCE_COMMIT
efi_source=$EFI_SOURCE
efi_source_variable=$SUPPLIED_EFI_VARIABLE
disk_sha256_before_boot1=$DISK_SHA256_BEFORE_BOOT1
disk_sha256_after_boot1_before_boot2=$DISK_SHA256_AFTER_BOOT1
disk_sha256_after_boot2=$DISK_SHA256_AFTER_BOOT2
efi_sha256=$EFI_SHA256
fixture_sha256=$FIXTURE_SHA256
qemu=$QEMU
ovmf_code=$OVMF_CODE
ovmf_vars=$OVMF_VARS
EOF
echo 'PASS: exact EFI candidate completed two LaraFS boots; disk hash persisted identically between boot 1 and boot 2; fixture loaded through VFS and executed in ring 3.'
