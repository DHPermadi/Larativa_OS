# LARATIVA OS Prototype 0.9.0 — Independent Review Brief

This brief is for an independent code review of the M9–M14 source foundations. Please review the actual source and tests, not only this document or the feature checklist.

## Review objective

Find correctness, safety, ABI, concurrency, memory-management, device-protocol, and build-system defects. Identify any source claim that is stronger than the implementation. Do not treat host tests or static source checkers as proof of device/runtime behavior.

## Current validation evidence

The latest local Linux validation run completed successfully:

- Clean Clang/LLD UEFI EFI build (PE32+ x86-64; 122,880 bytes at the time of the run).
- `tools/validate.sh`: EFI/core/memory/scheduler/M8.5 and M9–M14 source contracts; host tests; build source parity; Clang analyzer for the M9–M14 translation units.
- Host tests cover queue/parser/state-machine/descriptor/block-layer behavior, not real interrupt delivery, process isolation, NVMe persistence, xHCI enumeration, NIC traffic, audio DMA, or GPU execution.
- `git diff --check` passes.

Runtime limitations of this workspace: QEMU, OVMF firmware images, `/dev/kvm`, and PowerShell are unavailable. A QEMU attempt exits with a clear missing-binary error. Windows build-script parity has been checked by source-list comparison (44/44 C/ASM paths), but the PowerShell script has not been executed here.

## High-priority review targets

### M9 — Interrupt-driven input

Files:
- `kernel/arch/x86_64/idt.c`
- `kernel/arch/x86_64/interrupts.c`
- `kernel/arch/x86_64/ioapic.h`
- `kernel/gui/ps2.c`
- `kernel/gui/input.c`, `kernel/gui/input.h`
- `kernel/gui/desktop.c`
- `kernel/sched/scheduler.c`
- `tools/check_m9_interrupt_input.py`
- `tests/test_input_host.c`

Review IOAPIC redirection and masking, vector allocation, PS/2 PIC/APIC coexistence, ISR boundedness, EOI ordering, queue SPSC assumptions, overflow semantics, wakeup race between empty-check and task-block, and interrupt enable/disable restoration. Determine whether the IRQ path is actually reachable on the current boot path.

### M10 — User-mode proof of concept

Files:
- `kernel/mm/vmm.c`, `kernel/mm/memory.h`
- `kernel/arch/x86_64/gdt.c`, `kernel/arch/x86_64/idt.c`
- `kernel/sched/scheduler.c`, `kernel/sched/scheduler.h`
- `kernel/syscall/syscall.c`, `kernel/syscall/syscall.h`
- `kernel/process/process.c`, `kernel/process/user_demo.S`
- `tools/check_m10_user_mode.py`

Review CR3 ownership/initialization, kernel mappings in each address space, user PTE permissions, NX behavior, TSS RSP0 update timing, IRETQ user frame construction, syscall register ABI and clobbers, user pointer validation (including overflow and cross-page accesses), fault containment, and process/task cleanup. This is an embedded two-process proof of concept, not an ELF/general executable loader or complete process subsystem.

### M11 — Storage

Files:
- `kernel/drivers/storage/nvme.c`, `kernel/drivers/storage/nvme.h`
- `kernel/storage/block.c`, `kernel/storage/block.h`
- `kernel/fs/larafs.c`, `kernel/fs/larafs.h`
- `kernel/fs/vfs.c`
- `tools/check_m11_persistent_storage.py`
- `tests/test_block_host.c`, `tests/test_larafs_host.c`, `tests/test_vfs_host.c`

Review DMA buffer constraints, queue/PRP setup, command completion/timeout/error handling, flush semantics, write enable defaults, block RMW atomicity, LARAFS bounds and partial writes, EOF behavior, and whether any failure can report success after an incomplete write. Current LARAFS writes only in-place to existing files without changing size/metadata; no journal/COW/partition manager/crash recovery exists.

### M12 — USB HID / xHCI foundations

Files:
- `kernel/drivers/usb/hid_boot.c`, `kernel/drivers/usb/hid_boot.h`
- `kernel/drivers/usb/xhci_ring.c`, `kernel/drivers/usb/xhci_ring.h`
- `kernel/gui/input.c`, `kernel/gui/input.h`
- `tests/test_usb_host.c`, `tests/test_input_host.c`
- `tools/check_m12_m13_foundation.py`

Review HID boot-report bounds, rollover behavior, modifier/key mapping, mouse sign extension, event normalization, TRB size/alignment, link TRB/cycle-bit transitions, ring wrap and full/empty ambiguity. These are parser/ring primitives only: no xHCI controller bring-up, device enumeration, descriptor parsing, interrupter/event ring, transfer completion, or hotplug runtime.

### M13 — Network foundations

Files:
- `kernel/net/transport.c`, `kernel/net/transport.h`
- `kernel/net/net.c`, `kernel/net/net.h`
- `tests/test_net_transport_host.c`
- `tools/check_m12_m13_foundation.py`

Review DHCP TLV bounds, DNS compression pointer loops and packet bounds, TCP state transitions and invalid flags. The current TCP module is a limited connection-state core only; it is not a full TCP stack. There is no virtio-net/e1000 RX/TX driver, packet I/O is disabled, and TLS is not implemented (`packet_io_ready=false`, `tls_ready=false`).

### M14+ — DMA/audio foundations

Files:
- `kernel/mm/dma.c`, `kernel/mm/dma.h`
- `kernel/audio/ac97_bdl.c`, `kernel/audio/ac97_bdl.h`
- `tests/test_dma_host.c`, `tests/test_ac97_bdl_host.c`
- `tools/check_m14_dma_audio.py`

Review DMA alignment, physical/virtual address assumptions, address-mask arithmetic, overflow, IOMMU fail-closed behavior, allocation/release correctness, AC'97 BDL descriptor bounds and 32-bit address assumptions. No IOMMU domain mapping, AC'97/HDA controller streaming, Wi-Fi driver/firmware, or GPU driver is implemented.

## Build and CI

- `build.sh` and `build.ps1` should compile the same 44 C/ASM source files; `tools/check_build_source_parity.py` checks source-list parity.
- `tools/validate.sh` runs focused static/source contracts, host tests, and the M9–M14 Clang analyzer.
- `tools/validate_release_m9_m14.sh` additionally runs a QEMU/OVMF smoke test for the pre-existing M4 scheduler/IPC baseline. It is not an M9–M14 device acceptance test.
- `.github/workflows/m9-m14-foundations.yml` installs Clang/LLD/QEMU/OVMF and runs the source/host validation plus baseline boot. The workflow has not yet been executed on GitHub because no remote repository is configured/pushed.

## Questions for the reviewer

1. Are any M9/M10 interrupt, scheduler, CR3/TSS, syscall, or privilege-transition paths incorrect even if the static checks pass?
2. Is any user mapping writable/executable or supervisor-accessible contrary to the intended isolation?
3. Can NVMe/block/LARAFS report success after an incomplete write, corrupt metadata, or use an invalid DMA address?
4. Are xHCI TRB ring and HID parser semantics correct at wraparound and on malformed input?
5. Are DNS/DHCP parsers robust against malformed lengths, pointer loops, integer overflow, and truncated packets?
6. Are DMA allocation and AC'97 descriptors safe for real hardware constraints?
7. Which runtime acceptance tests and instrumentation are missing before these milestones can be called complete?
8. What should be fixed before any milestone beyond M9–M14 foundations is started?

## Required review output

Please return findings ordered by severity with exact file/function references, a concise explanation, a reproducer/test recommendation, and a proposed fix. Separate confirmed bugs from design risks and missing hardware/runtime evidence. Do not label a milestone complete based on static checks alone.


## Follow-up: Prototype 0.9.1 patches

The 0.9.1 working tree contains changes for C1/C2/H1/H2 plus selected medium findings. Review these exact files: `kernel/mm/user_layout.h`, `kernel/mm/vmm.c`, `kernel/process/process.c`, `kernel/sched/scheduler.c`, `kernel/drivers/storage/nvme.c`, `kernel/drivers/storage/nvme_queue_contract.h`, `kernel/gui/ps2.c`, `kernel/gui/desktop.c`, `kernel/gui/input.c`, `kernel/drivers/usb/xhci_ring.c`, and `kernel/net/transport.c`. New/updated tests are in `tests/test_vmm_user_layout_host.c`, `tests/test_nvme_queue_contract_host.c`, `tests/test_input_host.c`, `tests/test_usb_host.c`, and `tests/test_net_transport_host.c`. The M10 QEMU runner is `tools/run_m10_ring3_qemu.sh`; its runtime result is pending where QEMU/OVMF are unavailable.
