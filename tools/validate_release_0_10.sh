#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
echo '[0.10.5] Clean default build and complete source/host/analyzer validation.'
bash build.sh
bash tools/validate.sh
echo '[0.10.5] Focused Clang Static Analyzer.'
bash tools/analyze_m9_m14.sh
echo '[0.10.5] Dedicated runtime acceptance: long clock, baseline, ring 3, reaper, H1, H2, LaraFS persistence, ELF64 loader, LaraFS-to-VFS ELF reboot execution and 1000-cycle ELF reaper stress.'
bash tools/run_clock_accuracy_qemu.sh
bash tools/run_m8_4_qemu.sh
bash tools/run_m10_ring3_qemu.sh
bash tools/run_process_reaper_qemu.sh
bash tools/run_h1_nvme_fault_qemu.sh
bash tools/run_h2_irq_fallback_qemu.sh
bash tools/run_larafs_reboot_persistence_qemu.sh
bash tools/run_elf64_loader_qemu.sh
bash tools/run_larafs_elf_reboot_qemu.sh
for run in 1 2 3; do
  echo "[0.10.5] Task 1 ELF reaper QEMU run ${run}/3."
  bash tools/run_elf_reaper_stress_qemu.sh
done
echo 'PASS: LARATIVA OS 0.10.5 Task 2 release gate completed, including LaraFS ELF persistence/execution and three consecutive ELF reaper QEMU runs.'
