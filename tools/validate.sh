#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

# Ensure the EFI binary inspected by the milestone validators is freshly built.
bash "$ROOT/build.sh"

# M6-M8 source and PE contracts; these are static checks, not firmware runtime proof.
python3 tools/check_m6_filesystem_services.py
python3 tools/check_m7_native_gui.py
python3 tools/check_m8_platform.py

# Core invariants: EFI format, exception/memory, and scheduler context.
python3 tools/check_efi.py
python3 tools/check_kernel_core.py
python3 tools/check_memory_manager.py
python3 tools/check_scheduler_context.py

# Desktop polish plus the M9-M14 source contracts.
python3 tools/check_m8_5_polish.py
python3 tools/check_m9_interrupt_input.py
python3 tools/check_m10_user_mode.py
python3 tools/check_process_reaper.py
python3 tools/check_nvme_deadlines.py
python3 tools/check_pm_timer_clock.py
python3 tools/check_elf64_loader.py
python3 tools/check_elf_vfs_loader.py
python3 tools/check_larafs_elf_reboot_gate.py
python3 tools/check_elf64_spawn_lifecycle.py
python3 tools/check_reaper_baseline.py
python3 tools/check_runtime_fault_gates.py
python3 tools/check_m11_persistent_storage.py
python3 tools/check_m12_m13_foundation.py
python3 tools/check_m14_dma_audio.py
python3 tools/check_build_source_parity.py

# Regression tests for all host-testable subsystems and the ELF64 parser/fixture.
bash tests/run_host_tests.sh

echo 'PASS: LARATIVA M6-M8 + core + M8.5 + M9-M14 + ELF64/VFS loader + spawn lifecycle source/static/host validation completed.'
echo 'NOTE: Clang Static Analyzer is a separate release step (tools/analyze_m9_m14.sh); device/firmware runtime acceptance is separate again.'
