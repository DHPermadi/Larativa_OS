#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
echo '[0.10.3] Clean default build and complete source/host/analyzer validation.'
bash build.sh
bash tools/validate.sh
echo '[0.10.3] Focused Clang Static Analyzer.'
bash tools/analyze_m9_m14.sh
echo '[0.10.3] Dedicated runtime acceptance: long clock, baseline, ring 3, reaper, H1, H2, LaraFS persistence, ELF64 loader and 1000-cycle ELF reaper stress.'
bash tools/run_clock_accuracy_qemu.sh
bash tools/run_m8_4_qemu.sh
bash tools/run_m10_ring3_qemu.sh
bash tools/run_process_reaper_qemu.sh
bash tools/run_h1_nvme_fault_qemu.sh
bash tools/run_h2_irq_fallback_qemu.sh
bash tools/run_larafs_reboot_persistence_qemu.sh
bash tools/run_elf64_loader_qemu.sh
bash tools/run_elf_reaper_stress_qemu.sh
echo 'PASS: LARATIVA OS 0.10.3 Task 1 release gate completed: static/host/analyzer and all QEMU+OVMF runtime suites.'
