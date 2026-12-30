# LARATIVA OS Prototype 0.9.0 — Validation Record

## Artifact built in the current workspace

- Target: x86-64 UEFI application, PE32+.
- EFI path: `build/BOOTX64.EFI`.
- Size: 122,880 bytes.
- SHA-256: `a1519cd525b0819bea05ad2a729f48bdfef3c1ea1a796ddc36c2dc37dac87310`.
- Toolchain: Clang 17 + LLD.

## Validation executed

The following commands completed successfully in the Linux workspace:

```bash
bash build.sh
bash tools/validate.sh
```

The validation includes:

- EFI PE32+ format and entry-point/source checks.
- Kernel core, memory manager, interrupt-frame and scheduler source contracts.
- Complete 176-byte long-mode IRETQ frame offsets, selector/flags/RIP/stack validation contracts.
- M8.5 desktop/glyph/status regression contracts.
- M9 interrupt-input, M10 user-mode, M11 storage, M12/M13 transport-foundation, and M14 DMA/audio checks.
- Linux/Windows build source-list parity (44 C/ASM source paths).
- Host regression tests for storage, filesystem, VFS, input queues, graphics, HID/xHCI ring, DHCP/DNS/TCP state, DMA, AC'97 descriptors, audio mixer and browser parser.
- Clang Static Analyzer for 15 M9–M14 translation units; no diagnostics reported.
- `git diff --check`.

Latest full validation completed with exit code 0. The test log is distributed separately as `HOST_STATIC_VALIDATION.log` in the final review package.

## Runtime limitations

A QEMU boot attempt was made and returned exit code 2 because `qemu-system-x86_64` is not installed or available in PATH. OVMF firmware files and `/dev/kvm` are also unavailable in this workspace. PowerShell is unavailable, so the Windows build script was source-list compared but not executed.

Therefore this artifact has **not** passed an independently reproduced UEFI runtime test here. No claim is made that the following work end-to-end on hardware:

- M9 physical PS/2 IRQ delivery and desktop wakeup.
- M10 CPL3 transitions, process isolation, syscalls and fault containment.
- M11 NVMe write/flush/reboot persistence or crash recovery.
- M12 xHCI controller initialization, enumeration, USB HID and hotplug.
- M13 NIC packet RX/TX, complete TCP or TLS/HTTPS.
- M14 audio DMA streaming, Wi-Fi radio or GPU acceleration.

## Scope of this release

This is **Prototype 0.9.0 — M9–M14 Foundations**, not a completed M9–M14 hardware release. Host/static PASS is not runtime PASS. The per-milestone runtime acceptance criteria are specified in `ROADMAP.md` and `CLAUDE_REVIEW_BRIEF.md`.
