#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
command -v clang >/dev/null
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_larafs_host.c" "$ROOT/kernel/fs/larafs.c" -o "$TMP/test_larafs"
"$TMP/test_larafs"
python3 "$ROOT/tools/mk_larafs_image.py" --output "$TMP/LARAFS_TEST_IMAGE.img" --size-mib 2
"$TMP/test_larafs" "$TMP/LARAFS_TEST_IMAGE.img"
"$TMP/test_larafs" --persist-write "$TMP/LARAFS_TEST_IMAGE.img"
"$TMP/test_larafs" --persist-verify "$TMP/LARAFS_TEST_IMAGE.img"
KERNEL_SMOKE_SOURCE_HASH="$(sha256sum "$ROOT/kernel/process/elf_smoke_image.c" | awk '{print $1}')"
python3 "$ROOT/tools/generate_elf_smoke_image.py" --binary-output "$TMP/ELF_SMOKE_BINARY_ONLY.ELF"
[[ -s "$TMP/ELF_SMOKE_BINARY_ONLY.ELF" && ! -e "$TMP/elf_smoke_image.c" ]]
[[ "$(sha256sum "$ROOT/kernel/process/elf_smoke_image.c" | awk '{print $1}')" == "$KERNEL_SMOKE_SOURCE_HASH" ]]
echo 'PASS: binary-only ELF fixture generation does not create or modify C source under kernel/'
python3 "$ROOT/tools/generate_elf_smoke_image.py" \
  --binary-output "$TMP/ELF_SMOKE_IMAGE.ELF" \
  --c-output "$TMP/elf_smoke_image.c"
python3 "$ROOT/tools/mk_larafs_image.py" --output "$TMP/LARAFS_ELF_IMAGE.img" --size-mib 2 --elf-file "$TMP/ELF_SMOKE_IMAGE.ELF"
"$TMP/test_larafs" --expect-elf "$TMP/LARAFS_ELF_IMAGE.img" "$TMP/ELF_SMOKE_IMAGE.ELF"
clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_elf_vfs_loader_host.c" "$ROOT/kernel/process/elf_vfs.c" \
  "$ROOT/kernel/process/elf64.c" -o "$TMP/test_elf_vfs_loader"
"$TMP/test_elf_vfs_loader"
clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_tmpfs_host.c" "$ROOT/kernel/fs/tmpfs.c" -o "$TMP/test_tmpfs"
"$TMP/test_tmpfs"

clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_vfs_host.c" "$ROOT/kernel/fs/vfs.c" "$ROOT/kernel/fs/tmpfs.c" -o "$TMP/test_vfs"
"$TMP/test_vfs"

clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_block_host.c" "$ROOT/kernel/storage/block.c" -o "$TMP/test_block"

"$TMP/test_block"
clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_dma_host.c" "$ROOT/kernel/mm/dma.c" -o "$TMP/test_dma"
"$TMP/test_dma"

clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_usb_host.c" "$ROOT/kernel/drivers/usb/hid_boot.c" \
  "$ROOT/kernel/drivers/usb/xhci_ring.c" -o "$TMP/test_usb"
"$TMP/test_usb"

clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_ac97_bdl_host.c" "$ROOT/kernel/audio/ac97_bdl.c" -o "$TMP/test_ac97_bdl"
"$TMP/test_ac97_bdl"

clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/include" \
  "$ROOT/tests/test_net_transport_host.c" "$ROOT/kernel/net/transport.c" -o "$TMP/test_net_transport"
"$TMP/test_net_transport"

"$ROOT/tests/run_gui_host_tests.sh"
clang -std=c11 -Wall -Wextra -Werror \
  "$ROOT/tests/test_nvme_queue_contract_host.c" -o "$TMP/test_nvme_queue_contract"
"$TMP/test_nvme_queue_contract"
"$ROOT/tests/run_m8_host_tests.sh"

clang -std=c11 -Wall -Wextra -Werror \
  "$ROOT/tests/test_acpi_pm_timer_clock_host.c" -o "$TMP/test_acpi_pm_timer_clock"
"$TMP/test_acpi_pm_timer_clock"
python3 "$ROOT/tools/check_pm_timer_clock.py"
python3 "$ROOT/tools/check_reaper_stress_mode.py"

clang -std=c11 -Wall -Wextra -Werror \
  "$ROOT/tests/test_vmm_user_layout_host.c" -o "$TMP/test_vmm_user_layout"
"$TMP/test_vmm_user_layout"


clang -std=c11 -Wall -Wextra -Werror \
  "$ROOT/tests/test_elf64_loader_host.c" "$ROOT/kernel/process/elf64.c" -o "$TMP/test_elf64_loader"
"$TMP/test_elf64_loader"
clang -std=c11 -Wall -Wextra -Werror \
  "$ROOT/tests/test_clock_validation_host.c" -o "$TMP/test_clock_validation"
"$TMP/test_clock_validation"

clang -std=c11 -Wall -Wextra -Werror -I"$ROOT/kernel/process" \
  "$ROOT/tests/test_elf64_smoke_image_host.c" "$ROOT/kernel/process/elf64.c" \
  "$TMP/elf_smoke_image.c" -o "$TMP/test_elf64_smoke_image"
"$TMP/test_elf64_smoke_image"

# Direct invocation defaults to build/ and never creates generated files under kernel/.
python3 "$ROOT/tools/generate_elf_reaper_image.py"
[[ -s "$ROOT/build/elf_reaper_image.c" && -s "$ROOT/build/elf_reaper_image.h" ]]
[[ ! -e "$ROOT/kernel/process/elf_reaper_image.c" && ! -e "$ROOT/kernel/process/elf_reaper_image.h" ]]

# Host fixture compilation uses an isolated temporary output directory.
python3 "$ROOT/tools/generate_elf_reaper_image.py" --output-dir "$TMP"
[[ -s "$TMP/elf_reaper_image.c" && -s "$TMP/elf_reaper_image.h" ]]
[[ ! -e "$ROOT/kernel/process/elf_reaper_image.c" && ! -e "$ROOT/kernel/process/elf_reaper_image.h" ]]
clang -std=c11 -Wall -Wextra -Werror -I"$TMP" \
  "$ROOT/tests/test_elf64_reaper_image_host.c" "$ROOT/kernel/process/elf64.c" \
  "$TMP/elf_reaper_image.c" -o "$TMP/test_elf64_reaper_image"
"$TMP/test_elf64_reaper_image"
python3 "$ROOT/tools/check_elf64_spawn_lifecycle.py"
python3 "$ROOT/tools/check_reaper_baseline.py"

clang -std=c11 -Wall -Wextra -Werror \
  "$ROOT/tests/test_guarded_stack_fault_classifier.c" -o "$TMP/test_guarded_stack_fault_classifier"
"$TMP/test_guarded_stack_fault_classifier"
clang -std=c11 -Wall -Wextra -Werror \
  "$ROOT/tests/test_ist_foundation_classifier.c" -o "$TMP/test_ist_foundation_classifier"
"$TMP/test_ist_foundation_classifier"
clang -std=c11 -Wall -Wextra -Werror \
  "$ROOT/tests/test_actual_stack_overflow_classifier.c" -o "$TMP/test_actual_stack_overflow_classifier"
"$TMP/test_actual_stack_overflow_classifier"

python3 "$ROOT/tests/test_larafs_elf_disk_verifier.py"
python3 "$ROOT/tools/check_larafs_elf_reboot_gate.py"
bash "$ROOT/tests/test_larafs_runner_source_identity.sh"
bash "$ROOT/tests/test_write_zip_sha256.sh"
bash "$ROOT/tests/test_bundle_checksum_relocatable.sh"
