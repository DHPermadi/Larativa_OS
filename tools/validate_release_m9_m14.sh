#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

echo '[GATE] Clean-build current M9-M14 foundation EFI'
bash build.sh

echo '[GATE] Run core + M8.5 + M9-M14 source/static/host/analyzer validation'
bash tools/validate.sh


echo '[GATE] Run legacy exact-build UEFI scheduler/IPC boot smoke test'
# This baseline test proves UEFI boot and M4 scheduler/IPC only. It does not
# assert M9 IRQ delivery, M10 ring-3 isolation, M11 persistence, M12 xHCI,
# M13 packet I/O/TLS, or M14 device DMA. Those retain separate runtime gates.
bash tools/run_m8_4_qemu.sh

echo '[GATE] Run three M10 ring-3 runtime variants (yield/exit, loop, zero user RSP)'
bash tools/run_m10_ring3_qemu.sh

echo '[GATE] Run 1000-cycle process-reaper stress and free-page baseline check'
bash tools/run_process_reaper_qemu.sh

echo '[GATE] Run H1 NVMe timeout and bad-CID fault injection on disposable QEMU NVMe disk'
bash tools/run_h1_nvme_fault_qemu.sh

echo '[GATE] Run H2 PS/2 IRQ routing fallback (all, keyboard-only, mouse-only)'
bash tools/run_h2_irq_fallback_qemu.sh

echo '[GATE] Run LARAFS persistence write/flush, stop VM, reboot same NVMe image, read marker'
bash tools/run_larafs_reboot_persistence_qemu.sh

echo 'PASS: core + source/static/host/analyzer, baseline UEFI scheduler/IPC, ring-3, 1000-cycle reaper, H1/H2 fault injection, and LARAFS separate-boot persistence gates completed.'
echo 'PENDING: physical hardware, SMP, full NIC/TLS, xHCI controller enumeration, audio DMA and GPU acceptance remain outside this VM gate; see docs/ROADMAP.md.'
