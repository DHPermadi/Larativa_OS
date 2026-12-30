# Claude Review Response — LARATIVA OS 0.9.1

## Critical / High

| Finding | Source response | Local evidence | Remaining acceptance |
|---|---|---|---|
| C1: user PML4[1] occupied by firmware | Select an actually absent lower-half PML4 entry at runtime; reserve slot 128; derive user code/stack VA from selected slot; reject later kernel mappings into the reserved slot. | `test_vmm_user_layout_host.c`, `check_m10_user_mode.py`, clean EFI build. | QEMU/OVMF boot must show two `[PROC] Created isolated ring-3 task` lines and no preparation warning. |
| C2: ring-3 frame ends at `stack_top` and scheduler halts | User frame end may equal stack top; user resume checks only CS/SS and kernel-stack bounds; user RIP/RSP/RFLAGS are left to CPL3 execution/fault path. Rejection path logs the task and bounds. | `check_scheduler_context.py`, `check_m10_user_mode.py`, build of demo variants 1/2/3. | QEMU variants for yield/exit, preempted loop, and zero user RSP. |
| H1: NVMe timeout/late DMA and reused CID | Use unique nonzero CID; verify completion CID/SQID/SQ-head; timeout/mismatch poisons queue, disables controller, revokes PCI bus mastering, and all I/O uses a retained private DMA bounce page. | `test_nvme_queue_contract_host.c`, `check_m11_persistent_storage.py`, clean build and analyzer. | Inject timeout/stale completion against disposable QEMU NVMe device; verify no reuse and test write/flush/readback. |
| H2: desktop sleeps when PS/2 route fails | Block only when each detected PS/2 device is IRQ-driven; otherwise timer-backed `sti; hlt` leaves polling fallback active. | `check_m9_interrupt_input.py`; PS/2 init IRQ-save/flush check. | Force one/all I/O APIC routes to fail in QEMU and verify input/desktop responsiveness. |

## Medium fixes included

- PS/2 and HID F1/F2/F3/Tab/Esc use shared desktop key codes; HID F4 usage no longer aliases desktop F3.
- HID positive Y advances cursor downward; PS/2 motion convention remains separate.
- xHCI software ring tracks `used_count` and dequeue position; push refuses to overwrite a full ring until caller reclaims completed TRBs.
- DHCP reply parser requires matching BOOTP XID and six-byte `chaddr`.
- TCP state core accepts RST only for exact `RCV.NXT` in synchronized states, or a matching ACK in `SYN-SENT`.
- DMA validation does not use CPU NX as a DMA permission test (already present in 0.9.0 H1 follow-up).
- PS/2 initialization drains pending controller output with CPU interrupts held disabled before restoring flags (already present in 0.9.0 M9).

## Still open

- Process page tables/user code/user stack/guarded kernel stacks are not yet reclaimed by a deferred process reaper after process exit. Current user demo is bounded and small, but repeated process creation/exit would leak resources.
- DNS parser returns A records but does not resolve CNAME chains.
- xHCI has a host-tested transfer-ring primitive, not a controller driver; reclaim must be connected to real Transfer Event TRBs.
- NVMe quarantine has not been timeout-injection tested with a VM controller. Never test persistent writes against a host disk.
- No QEMU/OVMF runtime was available in this workspace. The runner `tools/run_m10_ring3_qemu.sh` returns exit code 2 with a clear missing-QEMU message. Claude's earlier QEMU results are external reports unless raw serial/QEMU logs and tested EFI hash are supplied.

## Local validation

- `bash build.sh`: PASS, EFI 125,440 bytes.
- `bash tools/validate.sh`: PASS; source contracts, host tests and Clang analyzer completed with exit code 0.
- `LARATIVA_USER_DEMO_VARIANT=1|2|3 bash build.sh`: all three variants compile.
- `bash tools/run_m10_ring3_qemu.sh`: NOT RUN; exit code 2 because `qemu-system-x86_64` is absent and no OVMF files are installed.

EFI SHA-256: `e1ee76ce015bc32824db382830db810bdcc52e267c4928526590831f8c1bb083`.
