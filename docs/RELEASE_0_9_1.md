# LARATIVA OS Prototype 0.9.1 — Independent Review Fixes

## Scope

Prototype 0.9.1 addresses critical and selected medium findings from the independent Claude review of Prototype 0.9.0. It does not claim that M9–M14 are complete hardware drivers.

## Critical fixes

- **C1 — Dynamic user PML4 slot:** the VMM scans the live kernel/firmware PML4 for a genuinely absent lower-half entry, skips diagnostic slot 128, and derives user code/stack virtual addresses from the selected slot. The implementation does not hard-code slot 2.
- **C2 — Ring-3 interrupt frame validation:** user frame bounds allow `frame_end == stack_top`; user resumes validate CS/SS and kernel-stack bounds without treating user RIP/RSP/RFLAGS as kernel invariants. Kernel tasks retain strict frame validation. Invalid frame paths log their reason/address before halting.
- **H1 — NVMe late completion/timeout:** queue command IDs are unique and non-zero; completion CID/SQID/SQ-head are verified. Timeout or mismatched completion quarantines the queue, attempts controller disable, and revokes PCI bus mastering. I/O uses a retained private bounce page so the controller is not DMA-writing into a caller buffer that may be reused.
- **H2 — Desktop polling fallback:** desktop blocks only if every detected PS/2 device is routed through an IRQ. A detected polling-only device keeps the desktop on timer-backed `sti; hlt` fallback.

## Additional regression fixes

- PS/2 set-1 and USB HID F1–F3/Tab/Esc map to shared desktop key codes.
- USB HID positive Y moves the cursor down.
- xHCI software producer ring tracks occupancy and rejects pushes while full; callers must reclaim completed TRBs explicitly.
- DHCP option parsing now requires the expected transaction ID and client hardware address.
- TCP state core rejects out-of-sequence RST in synchronized states and requires a matching ACK for SYN-SENT reset.

## Validation performed in this workspace

- Clean Clang/LLD EFI build.
- Full host test suite, including dynamic PML4 slot selection, NVMe command/completion contract, PS/2/HID normalization and HID cursor direction, xHCI full/reclaim behavior, DHCP identity match, and TCP reset checks.
- Core/M8.5/M9–M14 static source checkers and Clang analyzer as run by `tools/validate.sh`.
- Three user demo variants compile: (1) yield/exit, (2) timer-preempted loop, (3) zero user RSP loop. The scheduler emits a one-time marker after 1,024 user-context selections; QEMU variants 2/3 require it so two `[USER]` writes alone cannot create a false preemption PASS.

## Not verified here

QEMU and OVMF are not installed in the workspace. Therefore the new `tools/run_m10_ring3_qemu.sh` has not been run here, and C1/C2 are not independently runtime-accepted in this environment. The QEMU runner is wired into the release gate and GitHub Actions. NVMe controller timeout injection, virtual-disk write/flush/reboot persistence, hardware USB, live NIC/TCP/TLS, SMP, PowerShell build, and physical hardware remain untested.

## Required release evidence

Before marking C1/C2/H1/H2 accepted, archive the exact EFI SHA-256, source commit, QEMU/OVMF configuration, serial logs for all three M10 demo variants, and (for H1) a disposable virtual NVMe timeout/write/flush/readback test. Never enable persistent write testing against a host/production disk.


EFI candidate: `build/BOOTX64.EFI` — 125,440 bytes, SHA-256 `e1ee76ce015bc32824db382830db810bdcc52e267c4928526590831f8c1bb083`.
