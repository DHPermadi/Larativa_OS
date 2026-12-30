# LARATIVA OS — Architecture Blueprint

## Product goal

A genuinely independent x86-64 desktop operating system, initially targeting modern UEFI gaming PCs and workstations. The first release is not to claim feature parity; it is to establish a reliable boot-to-kernel path and expand against measurable compatibility tests.

## Layers

1. **Firmware boundary** — UEFI boot protocol; firmware supplies platform discovery and a loader environment. UEFI is an interface standard, not an OS kernel.
2. **LARATIVA Boot Manager** — eventually load the signed kernel and initramfs, validate boot metadata, obtain a memory map, and transfer control.
3. **LARATIVA Kernel** — x86-64 entry, GDT/IDT, exception handling, physical/virtual memory, page tables, scheduler, IPC, process model, syscall ABI.
4. **Hardware services** — ACPI, PCIe, USB, NVMe, SATA/AHCI, audio, Wi-Fi/Ethernet, GPU, input, power and thermal management. M5 has ACPI/PCI inventory and an early NVMe polling read-only path. M8 adds Ethernet/Wi-Fi protocol decoders and device inventory, HDA/AC97 detection, display-controller identification, but no DMA NIC/audio/GPU device backend.
5. **System services** — storage service, filesystem/VFS, tmpfs, network stack, device manager, audio service, security broker, package manager, user/session manager. M6 adds a boot-time storage/filesystem/VFS service registry; services still execute in ring 0. M8 adds network protocol, audio mix, display inventory and local-browser modules, also in ring 0.
6. **Graphics and desktop** — display server/compositor, window manager, input, fonts, accessibility, settings and shell. M7/M8.5 has an early UEFI GOP software framebuffer compositor and ring-0 windows. M9 adds PS/2 IRQ1/IRQ12 routing through I/O APIC, a bounded input queue, and event-blocked desktop wakeup; polling remains a fallback. USB HID and a user-mode display server remain future work.
7. **Application platform** — documented native ABI, SDK, app bundles, package signing, sandbox policy and developer tools.
8. **Compatibility and browser** — separate compatibility layers; evaluate Servo as a porting candidate, not a drop-in guaranteed component.

## Kernel design direction

- Rust `no_std` for most new kernel code, with small audited assembly routines for CPU entry and context switching.
- x86-64 first; ARM64 is a later port, not part of the first milestone.
- A first single-core preemptive round-robin scheduler and bounded IPC mailbox are implemented in M4. M10 adds a ring-3 proof-of-concept with two embedded demo processes, separate user page-table roots, CR3/TSS switching, and a small `int 0x80` syscall ABI. It is not a general process subsystem: ELF loading, process reclamation, capabilities and least-privilege services remain future work.
- Explicit driver model with user-mode drivers where safe and practical; only essential low-level drivers stay in kernel mode.
- Stable documented syscalls and versioned userspace ABI.
- M3 bootstrap memory manager currently uses UEFI conventional-memory descriptors, a 4 KiB physical bitmap, and the active UEFI four-level CR3 root. It caps managed physical space at 64 GiB and uses an inherited identity-map assumption until a dedicated direct-map is implemented.
- M4 adds xAPIC/x2APIC register access, local APIC periodic timer vector `0x40`, a best-effort PIT channel-2 calibration path, interrupt-frame switching, guarded kernel task stacks, TSS RSP0 updates and bounded mailboxes. The scheduler remains BSP/single-core; M10 adds a limited ring-3 demo path, not a complete user-mode OS runtime.
- M5 adds ACPI RSDP/XSDT/RSDT/MADT/MCFG parsing, PCI/PCIe enumeration, masked-by-default I/O APIC routing, hardware diagnostics, and an early polling NVMe single-block read path. IOMMU is not implemented; NVMe refuses DMA if DMAR/IVRS is present.
- M6 adds a block abstraction, LARAFS v1 (4096-byte blocks, checksummed 128-byte inode records, single contiguous extents), mount/stat/list/read, RAM-only tmpfs, VFS, and service manager. M11 adds opt-in NVMe read/write/flush and bounded in-place writes to existing LARAFS files without changing file size or metadata. Writes default to disabled. No partition manager, metadata journal/COW, create/delete/resize, or crash recovery exists.
- M7 obtains the UEFI GOP framebuffer before `ExitBootServices`, validates 32-bit RGB/BGR modes, adds clipped software drawing/alpha blend/bitmap text, and a small z-ordered desktop/window manager. M9 adds PS/2 set-1 keyboard/mouse IRQ handling through I/O APIC and a blocked/woken desktop task, with polling fallback. It remains direct framebuffer software rendering: no GPU acceleration, no xHCI/USB HID controller support, and no independently reproduced current-build runtime proof.
- M8 adds pure software Ethernet/ARP/IPv4/UDP decoders, Wi-Fi management-frame parsing, stereo S16 mixer, HDA/AC97 PCI discovery, display-controller identification and a bounded local HTML text-preview browser. M12 adds HID boot-report decoders and an xHCI producer-ring primitive; M13 adds DHCP/DNS parsers and a limited TCP state core; M14 adds an identity-mapped DMA page allocator (fails closed if IOMMU is present) and AC97 BDL builder. These are foundations only: no xHCI controller enumeration, NIC RX/TX, full TCP/TLS, Wi-Fi radio, audio streaming DMA, or GPU vendor command submission is enabled.
- Remaining architecture work includes a general executable loader, process teardown/reclamation, SMP-safe page-table/allocator locking, per-CPU exception state, robust blocking IPC, FPU/SIMD state switching, xHCI device enumeration, NIC packet drivers, a complete TCP/TLS implementation, IOMMU domains, audio streaming and GPU drivers.

## Security model without Defender-style product

No bundled Windows Defender and no forced Windows Update. Security is still core OS engineering:
- memory-safe defaults and kernel/user separation;
- process sandbox and capability permissions;
- signed boot and signed package verification (user-controlled policy);
- firewall and network permissions;
- transparent security advisories and manual, user-approved update flow;
- rollback/recovery and local backups.

Disabling automatic updates increases exposure to known vulnerabilities. The UI must show pending critical fixes clearly without downloading or installing them without user approval.

## Milestone gates

- M0: UEFI bring-up executable runs in a UEFI virtual machine.
- M1: loader obtains memory map and safely transfers control after `ExitBootServices`.
- M2: kernel exception/interrupt path and serial/debug logging.
- M3: physical page allocator and virtual memory.
- M4: Local APIC timer, single-core ring-0 scheduler and IPC groundwork (code/static checks complete; VM runtime pending).
- M5: ACPI/PCI enumeration and block-device read-only driver.
- M6/M11: filesystem, VFS and service manager (LARAFS metadata read-only; M11 supports only opt-in existing-file in-place writes; tmpfs volatile).
- M7/M9: graphics compositor and PS/2 input IRQ foundation (EFI/static/host tests pass; I/O APIC input runtime test pending).
- M8/M12–M14: Ethernet/ARP/IPv4/UDP and 802.11 parsing, HID/xHCI ring primitives, DHCP/DNS/TCP state core, DMA/AC97 descriptor foundations, PCM mixer, hardware inventory and local HTML viewer (EFI/static/host tests pass; hardware transports and runtime pending).
- M8: networking, audio, GPU acceleration and browser port.
- M9: interrupt-driven PS/2 input and desktop event wake (source/host/static pass; runtime pending).
- M10–M14: ring-3 demo, constrained storage writes, USB/network/DMA foundations (source/host/static pass; all device/runtime acceptance gates still pending).

Each milestone must have reproducible tests; do not call a feature complete just because a screen or mock interface exists.
