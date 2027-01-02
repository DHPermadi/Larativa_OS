#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD="$ROOT/build"
mkdir -p "$BUILD"
command -v clang >/dev/null || { echo 'clang is required'; exit 1; }
command -v lld-link >/dev/null || { echo 'lld-link is required'; exit 1; }

COMMON=(--target=x86_64-pc-win32-coff -std=c11 -O2 -ffreestanding
  -fno-stack-protector -fno-builtin -fno-unwind-tables
  -fno-asynchronous-unwind-tables -mno-red-zone -mgeneral-regs-only
  -Wall -Wextra -Werror -I"$ROOT/kernel/include" -I"$ROOT/kernel/arch/x86_64" -I"$ROOT/kernel/process" -I"$BUILD")
MEMORY_BOUNDARY_TEST="${LARATIVA_MEMORY_BOUNDARY_TEST:-0}"
case "$MEMORY_BOUNDARY_TEST" in 0|1) ;; *) echo 'LARATIVA_MEMORY_BOUNDARY_TEST must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$MEMORY_BOUNDARY_TEST" == "1" ]]; then
  COMMON+=(-DLARATIVA_MEMORY_BOUNDARY_TEST=1)
fi
ROOM_ISOLATION_TEST="${LARATIVA_ROOM_ISOLATION_TEST:-0}"
case "$ROOM_ISOLATION_TEST" in 0|1) ;; *) echo 'LARATIVA_ROOM_ISOLATION_TEST must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$ROOM_ISOLATION_TEST" == "1" ]]; then COMMON+=(-DLARATIVA_ROOM_ISOLATION_TEST=1); fi
GUARDED_STACK_FAULT_TEST="${LARATIVA_GUARDED_STACK_FAULT_TEST:-0}"
case "$GUARDED_STACK_FAULT_TEST" in 0|1) ;; *) echo 'LARATIVA_GUARDED_STACK_FAULT_TEST must be 0 or 1' >&2; exit 1 ;; esac
GUARDED_STACK_FAULT_NEGATIVE="${LARATIVA_GUARDED_STACK_FAULT_NEGATIVE:-0}"
case "$GUARDED_STACK_FAULT_NEGATIVE" in 0|1) ;; *) echo 'LARATIVA_GUARDED_STACK_FAULT_NEGATIVE must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$GUARDED_STACK_FAULT_NEGATIVE" == "1" && "$GUARDED_STACK_FAULT_TEST" != "1" ]]; then
  echo 'LARATIVA_GUARDED_STACK_FAULT_NEGATIVE=1 requires LARATIVA_GUARDED_STACK_FAULT_TEST=1' >&2
  exit 1
fi
if [[ "$GUARDED_STACK_FAULT_TEST" == "1" ]]; then COMMON+=(-DLARATIVA_GUARDED_STACK_FAULT_TEST=1); fi
if [[ "$GUARDED_STACK_FAULT_NEGATIVE" == "1" ]]; then COMMON+=(-DLARATIVA_GUARDED_STACK_FAULT_NEGATIVE=1); fi
IST_FOUNDATION_TEST="${LARATIVA_IST_FOUNDATION_TEST:-0}"
case "$IST_FOUNDATION_TEST" in 0|1) ;; *) echo 'LARATIVA_IST_FOUNDATION_TEST must be 0 or 1' >&2; exit 1 ;; esac
IST_FOUNDATION_NEGATIVE="${LARATIVA_IST_FOUNDATION_NEGATIVE:-0}"
case "$IST_FOUNDATION_NEGATIVE" in 0|1) ;; *) echo 'LARATIVA_IST_FOUNDATION_NEGATIVE must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$IST_FOUNDATION_NEGATIVE" == "1" && "$IST_FOUNDATION_TEST" != "1" ]]; then
  echo 'LARATIVA_IST_FOUNDATION_NEGATIVE=1 requires LARATIVA_IST_FOUNDATION_TEST=1' >&2
  exit 1
fi
if [[ "$IST_FOUNDATION_TEST" == "1" ]]; then COMMON+=(-DLARATIVA_IST_FOUNDATION_TEST=1); fi
if [[ "$IST_FOUNDATION_NEGATIVE" == "1" ]]; then COMMON+=(-DLARATIVA_IST_FOUNDATION_NEGATIVE=1); fi
ACTUAL_STACK_OVERFLOW_TEST="${LARATIVA_ACTUAL_STACK_OVERFLOW_TEST:-0}"
ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER="${LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER:-0}"
ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD="${LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD:-0}"
for setting in "$ACTUAL_STACK_OVERFLOW_TEST" "$ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER" "$ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD"; do
  case "$setting" in 0|1) ;; *) echo 'Actual stack overflow test flags must be 0 or 1' >&2; exit 1 ;; esac
done
if [[ "$ACTUAL_STACK_OVERFLOW_TEST" != "1" && ( "$ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER" == "1" || "$ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD" == "1" ) ]]; then
  echo 'Actual stack overflow negative variants require LARATIVA_ACTUAL_STACK_OVERFLOW_TEST=1' >&2
  exit 1
fi
if [[ "$ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER" == "1" && "$ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD" == "1" ]]; then
  echo 'Actual stack overflow negative variants are mutually exclusive' >&2
  exit 1
fi
if [[ "$ACTUAL_STACK_OVERFLOW_TEST" == "1" ]]; then COMMON+=(-DLARATIVA_ACTUAL_STACK_OVERFLOW_TEST=1); fi
if [[ "$ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER" == "1" ]]; then COMMON+=(-DLARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER=1); fi
if [[ "$ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD" == "1" ]]; then COMMON+=(-DLARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD=1); fi
PROCESS_REAPER_STRESS="${LARATIVA_ENABLE_PROCESS_REAPER_STRESS:-0}"
case "$PROCESS_REAPER_STRESS" in 0|1) ;; *) echo 'LARATIVA_ENABLE_PROCESS_REAPER_STRESS must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$PROCESS_REAPER_STRESS" == "1" ]]; then
  COMMON+=(-DLARATIVA_ENABLE_PROCESS_REAPER_STRESS=1)
fi
ELF_LOADER_SMOKE="${LARATIVA_ELF_LOADER_SMOKE:-0}"
case "$ELF_LOADER_SMOKE" in 0|1) ;; *) echo 'LARATIVA_ELF_LOADER_SMOKE must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$ELF_LOADER_SMOKE" == "1" ]]; then
  COMMON+=(-DLARATIVA_ELF_LOADER_SMOKE=1)
fi
LARAFS_ELF_REBOOT_TEST="${LARATIVA_LARAFS_ELF_REBOOT_TEST:-0}"
case "$LARAFS_ELF_REBOOT_TEST" in 0|1) ;; *) echo 'LARATIVA_LARAFS_ELF_REBOOT_TEST must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$LARAFS_ELF_REBOOT_TEST" == "1" && "$ELF_LOADER_SMOKE" != "1" ]]; then
  echo 'LARATIVA_LARAFS_ELF_REBOOT_TEST=1 requires LARATIVA_ELF_LOADER_SMOKE=1' >&2
  exit 1
fi
if [[ "$LARAFS_ELF_REBOOT_TEST" == "1" ]]; then COMMON+=(-DLARATIVA_LARAFS_ELF_REBOOT_TEST=1); fi
ELF_LOADER_FIRST="${LARATIVA_ELF_LOADER_FIRST:-0}"
case "$ELF_LOADER_FIRST" in 0|1) ;; *) echo 'LARATIVA_ELF_LOADER_FIRST must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$ELF_LOADER_FIRST" == "1" && "$ELF_LOADER_SMOKE" != "1" ]]; then
  echo 'LARATIVA_ELF_LOADER_FIRST=1 requires LARATIVA_ELF_LOADER_SMOKE=1' >&2; exit 1
fi
if [[ "$ELF_LOADER_FIRST" == "1" ]]; then COMMON+=(-DLARATIVA_ELF_LOADER_FIRST=1); fi
PROCESS_REAPER_ELF_STRESS="${LARATIVA_PROCESS_REAPER_ELF_STRESS:-0}"
case "$PROCESS_REAPER_ELF_STRESS" in 0|1) ;; *) echo 'LARATIVA_PROCESS_REAPER_ELF_STRESS must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$PROCESS_REAPER_ELF_STRESS" == "1" && "$PROCESS_REAPER_STRESS" != "1" ]]; then
  echo 'LARATIVA_PROCESS_REAPER_ELF_STRESS=1 requires LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1' >&2; exit 1
fi
if [[ "$PROCESS_REAPER_ELF_STRESS" == "1" ]]; then COMMON+=(-DLARATIVA_PROCESS_REAPER_ELF_STRESS=1); fi
CLOCK_VALIDATION_LONG="${LARATIVA_CLOCK_VALIDATION_LONG:-0}"
case "$CLOCK_VALIDATION_LONG" in 0|1) ;; *) echo 'LARATIVA_CLOCK_VALIDATION_LONG must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$CLOCK_VALIDATION_LONG" == "1" ]]; then
  COMMON+=(-DLARATIVA_CLOCK_VALIDATION_LONG=1)
fi
REAPER_STRESS_FAST="${LARATIVA_REAPER_STRESS_FAST:-0}"
case "$REAPER_STRESS_FAST" in 0|1) ;; *) echo 'LARATIVA_REAPER_STRESS_FAST must be 0 or 1' >&2; exit 1 ;; esac
if [[ "$REAPER_STRESS_FAST" == "1" && "$PROCESS_REAPER_STRESS" != "1" ]]; then
  echo 'LARATIVA_REAPER_STRESS_FAST=1 requires LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1' >&2; exit 1
fi
case "${LARATIVA_NVME_FAULT_INJECTION:-}" in
  timeout) COMMON+=(-DLARATIVA_NVME_TEST_INJECT_TIMEOUT=1) ;;
  badcid) COMMON+=(-DLARATIVA_NVME_TEST_INJECT_BAD_CID=1) ;;
  "") ;;
  *) echo 'LARATIVA_NVME_FAULT_INJECTION must be empty, timeout, or badcid' >&2; exit 1 ;;
esac
if [[ "${LARATIVA_TEST_IOAPIC_FAIL_IRQ1:-0}" == "1" ]]; then
  COMMON+=(-DLARATIVA_TEST_IOAPIC_FAIL_IRQ1=1)
fi
if [[ "${LARATIVA_TEST_IOAPIC_FAIL_IRQ12:-0}" == "1" ]]; then
  COMMON+=(-DLARATIVA_TEST_IOAPIC_FAIL_IRQ12=1)
fi
if [[ "${LARATIVA_TEST_H2_IRQ_FALLBACK:-0}" == "1" ]]; then
  COMMON+=(-DLARATIVA_TEST_H2_IRQ_FALLBACK=1)
fi
if [[ "${LARATIVA_LARAFS_REBOOT_TEST:-0}" == "1" ]]; then
  COMMON+=(-DLARATIVA_LARAFS_REBOOT_TEST=1)
fi
SOURCES=(
  "$ROOT/boot/larativa_efi.c"
  "$ROOT/kernel/kernel.c"
  "$ROOT/kernel/arch/x86_64/gdt.c"
  "$ROOT/kernel/arch/x86_64/idt.c"
  "$ROOT/kernel/arch/x86_64/ist.c"
  "$ROOT/kernel/arch/x86_64/interrupts.c"
  "$ROOT/kernel/arch/x86_64/apic.c"
  "$ROOT/kernel/arch/x86_64/ioapic.c"
  "$ROOT/kernel/firmware/acpi.c"
  "$ROOT/kernel/bus/pci/pci.c"
  "$ROOT/kernel/drivers/storage/nvme.c"
  "$ROOT/kernel/drivers/usb/hid_boot.c"
  "$ROOT/kernel/drivers/usb/xhci_ring.c"
  "$ROOT/kernel/storage/block.c"
  "$ROOT/kernel/fs/larafs.c"
  "$ROOT/kernel/fs/tmpfs.c"
  "$ROOT/kernel/fs/vfs.c"
  "$ROOT/kernel/services/service.c"
  "$ROOT/kernel/gui/graphics.c"
  "$ROOT/kernel/gui/input.c"
  "$ROOT/kernel/gui/ps2.c"
  "$ROOT/kernel/gui/desktop.c"
  "$ROOT/kernel/net/net.c"
  "$ROOT/kernel/net/transport.c"
  "$ROOT/kernel/net/wifi_core.c"
  "$ROOT/kernel/audio/audio.c"
  "$ROOT/kernel/audio/ac97_bdl.c"
  "$ROOT/kernel/audio/mixer.c"
  "$ROOT/kernel/display/gpu.c"
  "$ROOT/kernel/browser/browser.c"
  "$ROOT/kernel/browser/browser_service.c"
  "$ROOT/kernel/diagnostics/hardware.c"
  "$ROOT/kernel/sched/scheduler.c"
  "$ROOT/kernel/syscall/syscall.c"
  "$ROOT/kernel/process/process.c"
  "$ROOT/kernel/process/elf64.c"
  "$ROOT/kernel/process/elf_vfs.c"
  "$ROOT/kernel/drivers/serial.c"
  "$ROOT/kernel/mm/phys.c"
  "$ROOT/kernel/mm/dma.c"
  "$ROOT/kernel/mm/vmm.c"
  "$ROOT/kernel/mm/guarded_stack.c"
  "$ROOT/kernel/mm/diagnostics.c"
  "$ROOT/kernel/mm/protect_image.c"
)
if [[ "$MEMORY_BOUNDARY_TEST" == "1" ]]; then
  SOURCES+=("$ROOT/kernel/process/memory_boundary_tests.c")
fi
if [[ "$ROOM_ISOLATION_TEST" == "1" ]]; then SOURCES+=("$ROOT/kernel/process/room_isolation_tests.c"); fi
if [[ "$ACTUAL_STACK_OVERFLOW_TEST" == "1" ]]; then
  SOURCES+=("$ROOT/kernel/mm/actual_stack_overflow_test.c")
fi
if [[ "$ELF_LOADER_SMOKE" == "1" ]]; then
  python3 "$ROOT/tools/generate_elf_smoke_image.py" \
    --binary-output "$BUILD/ELF_SMOKE_IMAGE.ELF" \
    --c-output "$BUILD/elf_smoke_image.c"
  SOURCES+=("$BUILD/elf_smoke_image.c")
fi
if [[ "$PROCESS_REAPER_ELF_STRESS" == "1" ]]; then
  python3 "$ROOT/tools/generate_elf_reaper_image.py" --output-dir "$BUILD"
  SOURCES+=("$BUILD/elf_reaper_image.c")
fi
OBJECTS=()
for source in "${SOURCES[@]}"; do
  relative="${source#"$ROOT"/}"
  object_name="${relative//\//_}"
  object="$BUILD/${object_name%.*}.obj"
  clang "${COMMON[@]}" -c "$source" -o "$object"
  OBJECTS+=("$object")
done
USER_DEMO_VARIANT="${LARATIVA_USER_DEMO_VARIANT:-1}"
case "$USER_DEMO_VARIANT" in 1|2|3) ;; *) echo 'LARATIVA_USER_DEMO_VARIANT must be 1, 2, or 3' >&2; exit 1 ;; esac
ASSEMBLY_SOURCES=(
  "$ROOT/kernel/arch/x86_64/descriptor_load.S"
  "$ROOT/kernel/arch/x86_64/interrupt_stubs.S"
)
if [[ "$MEMORY_BOUNDARY_TEST" == "1" ]]; then
  ASSEMBLY_SOURCES+=("$ROOT/kernel/process/memory_boundary_test.S")
fi
if [[ "$GUARDED_STACK_FAULT_TEST" == "1" ]]; then
  ASSEMBLY_SOURCES+=("$ROOT/kernel/mm/guarded_stack_fault.S")
fi
if [[ "$IST_FOUNDATION_TEST" == "1" ]]; then
  ASSEMBLY_SOURCES+=("$ROOT/kernel/arch/x86_64/ist_probe.S")
fi
if [[ "$ACTUAL_STACK_OVERFLOW_TEST" == "1" ]]; then
  ASSEMBLY_SOURCES+=("$ROOT/kernel/mm/actual_stack_overflow_probe.S")
fi
if [[ "$ROOM_ISOLATION_TEST" == "1" ]]; then ASSEMBLY_SOURCES+=("$ROOT/kernel/process/room_isolation_test.S"); fi
for source in "${ASSEMBLY_SOURCES[@]}"; do
  relative="${source#"$ROOT"/}"
  object_name="${relative//\//_}"
  object="$BUILD/${object_name%.*}.obj"
  clang --target=x86_64-pc-win32-coff -c "$source" -o "$object"
  OBJECTS+=("$object")
done
USER_DEMO_OBJECT="$BUILD/kernel_process_user_demo.obj"
USER_DEMO_DEFS=("-DLARATIVA_USER_DEMO_VARIANT=$USER_DEMO_VARIANT" "-DLARATIVA_REAPER_STRESS_FAST=$REAPER_STRESS_FAST")
if [[ "$PROCESS_REAPER_STRESS" == "1" ]]; then
  USER_DEMO_DEFS+=("-DLARATIVA_ENABLE_PROCESS_REAPER_STRESS=1")
fi
clang --target=x86_64-pc-win32-coff "${USER_DEMO_DEFS[@]}" \
  -c "$ROOT/kernel/process/user_demo.S" -o "$USER_DEMO_OBJECT"
OBJECTS+=("$USER_DEMO_OBJECT")

lld-link /Brepro /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 \
  /out:"$BUILD/BOOTX64.EFI" /map:"$BUILD/BOOTX64.map" "${OBJECTS[@]}"
echo "Built: $BUILD/BOOTX64.EFI"
echo "Built M9-M14 foundations; ring-3 demo variant=$USER_DEMO_VARIANT (1=yield, 2=loop, 3=zero-rsp). Runtime validation remains a separate gate."
mkdir -p "$ROOT/boot_usb/EFI/BOOT"
cp "$BUILD/BOOTX64.EFI" "$ROOT/boot_usb/EFI/BOOT/BOOTX64.EFI"
if command -v sha256sum >/dev/null; then
  (cd "$ROOT" && sha256sum build/BOOTX64.EFI boot_usb/EFI/BOOT/BOOTX64.EFI > build/SHA256SUMS.txt)
elif command -v shasum >/dev/null; then
  (cd "$ROOT" && shasum -a 256 build/BOOTX64.EFI boot_usb/EFI/BOOT/BOOTX64.EFI > build/SHA256SUMS.txt)
fi

{
  echo "project-version: 0.10.12"
  echo "clang: $(clang --version | head -n 1)"
  echo "lld-link: $(lld-link --version | head -n 1)"
  echo "target: x86_64-pc-win32-coff"
  echo "compiler-target: x86_64-pc-win32-coff"
  echo "host-kernel: $(uname -srm 2>/dev/null || echo unknown)"
  echo "reproducible-link: /Brepro"
  echo "user-demo-variant: $USER_DEMO_VARIANT"
  echo "reaper-stress-fast: $REAPER_STRESS_FAST"
  echo "clock-validation-long: $CLOCK_VALIDATION_LONG"
  echo "elf-loader-smoke: $ELF_LOADER_SMOKE"
  echo "memory-boundary-test: $MEMORY_BOUNDARY_TEST"
  echo "room-isolation-test: $ROOM_ISOLATION_TEST"
  echo "guarded-stack-fault-test: $GUARDED_STACK_FAULT_TEST"
  echo "guarded-stack-fault-negative: $GUARDED_STACK_FAULT_NEGATIVE"
  echo "ist-foundation-test: $IST_FOUNDATION_TEST"
  echo "ist-foundation-negative: $IST_FOUNDATION_NEGATIVE"
  echo "actual-stack-overflow-test: $ACTUAL_STACK_OVERFLOW_TEST"
  echo "actual-stack-overflow-negative-other-owner: $ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER"
  echo "actual-stack-overflow-negative-high-guard: $ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD"
  echo "larafs-elf-reboot-test: $LARAFS_ELF_REBOOT_TEST"
  echo "elf-loader-first: $ELF_LOADER_FIRST"
  echo "process-reaper-elf-stress: $PROCESS_REAPER_ELF_STRESS"
  echo "max-scheduler-tasks: 32"
} > "$BUILD/TOOLCHAIN.txt"
echo 'Runtime validation still requires a UEFI VM (QEMU + OVMF).'
