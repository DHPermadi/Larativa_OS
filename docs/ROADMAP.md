# LARATIVA OS Roadmap

Milestones are accepted only when source/build/host/static checks and the specified QEMU/OVMF runtime tests pass. Hardware claims require hardware evidence separately.

| Milestone | Implemented foundation | Runtime acceptance | Current status |
|---|---|---|---|
| M0–M3 | UEFI boot, GDT/TSS/IDT, exceptions, memory map, allocator, VMM, page teardown and guarded stacks | Boot exact EFI; memory/page-table/fault tests; reaper reclamation stress | Source/host/static PASS; user-reported Task 1 QEMU pass, broader runtime gates pending |
| M4 | APIC timer, ring-0 scheduler, IPC, complete 176-byte IRETQ frame with RSP/SS | >=8192 context switches; both workers; exact IPC; no faults | Prior runtime reports are external evidence; Task 1 user report covers the reaper stress only, other QEMU gates remain pending |
| M5 | ACPI/PCI/I/O APIC, NVMe discovery, invariant-TSC or ACPI PM timer deadline clock, TMR_VAL_EXT width decode, triple sampling, bounded 1s/15s clock gates with up to three retries and CAP.TO | q35 PM timer accuracy; H1 timeout/bad-CID injection; controller quarantine; no late DMA | Source/host/static PASS; QEMU pending |
| M6 | LaraFS/tmpfs/VFS, bounded in-place write, block RMW/flush, explicit write gate | Disposable virtual NVMe write/flush/readback across two separate UEFI boots | Task 2 ELF two-boot QEMU PASS reported by user from Claude using exact packaged EFI; not reproduced in this workspace; no journal/power-loss recovery |
| M7–M8.5 | GOP desktop, input event queue, service-state UI, browser/audio/network foundations | Boot exact EFI, desktop, input and service-state checks | Source/host/static PASS; QEMU pending |
| M9 | PS/2 IRQ1/IRQ12 via I/O APIC, bounded ISR, event queue, desktop wake and polling fallback | Normal IRQ routing; inject all/kbd/mouse route failures; F3 fallback; no lost wake/input | Source/host/static PASS; QEMU H2 pending |
| M10 | Ring-3 demos, separate roots/pages, CR3/TSS, `int 0x80`, pointer checks, deferred reaper, restricted static PIC ELF64 `ET_DYN` loader; Prototype 0.10.7 audits inherited effective-USER mappings, makes generic kernel mapping APIs supervisor-only, confines USER mappings to the process slot, calculates effective ancestor permissions and logs ring-3 security faults | Three ring-3 variants; 1,000 create/exit; free-page baseline recovery; ELF RX/RW/BSS smoke; failed-load rollback; Prototype 0.10.7 kernel/cross-process memory, I/O, MMIO and syscall-pointer negative tests | 0.10.7 QEMU/OVMF acceptance pending; no physical-hardware, file-permission, IOMMU/DMA or Secure Boot claim |
| M11 | NVMe CID/quarantine, deadline clock + CAP.TO, opt-in block write/flush, bounded LaraFS file write | Timeout/bad-CID injection; clean two-boot write/flush/readback on disposable image | Source/host/static PASS; QEMU gates pending; no journal/crash recovery |
| M12 | HID boot keyboard/mouse parser, software xHCI transfer ring | xHCI controller init, command/event rings, USB enumeration/descriptors, IRQ, hotplug | Parser/ring host PASS; controller driver not implemented |
| M13 | DHCP options, DNS A/compression parser, limited TCP state core | virtio-net/e1000 RX/TX, DHCP/DNS transactions, full TCP data/retransmit/window/timers, TLS/HTTPS | Parser/state host PASS; NIC data plane/TLS not implemented |
| M14+ | DMA allocator with address-mask checks and IOMMU fail-closed, AC'97 BDL builder | IOMMU domain, controller DMA completion, audio stream, Wi-Fi and GPU | Host/static foundation PASS; hardware paths not implemented |

## 0.10.7 — M10 ring-3 memory boundary hardening

This stage only hardens process/kernel memory boundaries. Before a process root is published, inherited PML4 branches with USER access are audited down to 1 GiB, 2 MiB and 4 KiB leaves; inherited effective-USER mappings outside the selected private slot and invalid page-table walks reject root creation and emit a `[SECURITY]` event. Inherited kernel/firmware PML4 entries are copied with USER cleared. Generic VMM map/unmap/protect entry points are supervisor-only; process USER map/protect APIs are restricted to the private slot and W^X. VMM translation computes effective U/S and RW by AND across levels and NX by OR across levels.

The opt-in `LARATIVA_MEMORY_BOUNDARY_TEST=1` build includes adversarial ring-3 fixtures; normal EFI builds omit them. QEMU acceptance must verify valid demo WRITE/YIELD/EXIT, kernel and cross-process read/write faults, surviving kernel/process canaries, port I/O #GP, framebuffer MMIO #PF, four invalid syscall WRITE pointers returning `-EFAULT`, existing ELF loader/LaraFS host tests, and a desktop boot/screenshot. No result is PASS until exact-commit QEMU/OVMF evidence is available.

File permissions/capabilities, filesystem syscalls, IPC syscalls, GUI process isolation, Secure Boot, IOMMU/DMA isolation, physical attacker resistance, M12 USB, M13 network and M14 hardware are not part of this stage.

## 0.10.5 — LaraFS/VFS ELF loading (Task 2)

The new `larativa_process_spawn_elf_from_vfs()` accepts an absolute VFS path to a regular file no larger than 1 MiB. It stats the file, allocates bounded kernel pages, reads the complete advertised length, rejects short/error reads, re-stats inode and size, and only then invokes the existing static PIC ELF64 loader. All normal exits converge on a common temporary-buffer release path. Host tests cover missing, truncated, oversized, non-ELF, directory, I/O failure, inode replacement, allocation failure, and invalid path cases.

A new QEMU gate creates a disposable LaraFS image with a zero-filled, preallocated `/BIN/ELFSMOKE.ELF` extent. Boot 1 writes, flushes and reads back the exact fixture without executing it. A second independent UEFI/QEMU boot reuses the same disk, verifies the fixture bytes, loads through VFS, and requires the ring-3 RX/RW/BSS success marker. The user subsequently supplied Claude results reporting PASS on the exact packaged EFI SHA-256 `246cdf3dfc79a88498e62d7657ef127407dce74e845720dd6c197d658b199196`, including first-boot persistence and second-boot ring-3 execution. This is recorded as externally reported evidence, not a runtime test reproduced in this workspace.

## 0.10.6 — exact EFI replay, disk hashes, ZIP checksums

The LaraFS ELF two-boot runner accepts only `LARAFS_ELF_REBOOT_EFI=/path/to/BOOTX64.EFI` to boot an already-built candidate without invoking the build script. A stale `ELF_REAPER_EFI` value is deliberately ignored because it belongs to the separate process-reaper stress runner. It still generates the disk fixture from the checked-out source, records the EFI SHA-256, and captures disk-image snapshots before boot 1, between boot 1 and boot 2, and after boot 2. The verifier requires a zero fixture extent before boot 1, exact fixture persistence after boot 1, no writes outside that extent, and a byte-identical disk after boot 2.

The release packager writes an adjacent `<package>.zip.sha256` sidecar for every ZIP in the export directory. Verify one with `sha256sum -c <package>.zip.sha256`, or generate sidecars for several ZIPs with `bash tools/write_zip_sha256.sh package-a.zip package-b.zip`.

Local source/host/static checks are the release evidence for 0.10.6. QEMU/OVMF was not run in this workspace. The 0.10.5 two-boot PASS is user-relayed external Claude evidence and is not claimed as a test of the new commit.

## 0.10.0 — Static PIC ELF64 loader foundation

The first loader accepts only bounded little-endian AMD64 static PIC `ET_DYN` images. It rejects `ET_EXEC`, `PT_INTERP`, `PT_DYNAMIC`, REL/RELA and dynamic symbol metadata, TLS, executable GNU stack, unknown program-header types, overlapping load pages, W+X segments, overflow, invalid file bounds, and out-of-slot addresses. It loads RX and RW/NX pages, zeroes BSS, creates a guarded RW/NX stack, and tracks every owned page for rollback/reaper cleanup.

The generated CPL3 ELF smoke fixture verifies RX/RW mapping and BSS zero-fill through the regular syscall ABI. It is included only in the special `LARATIVA_ELF_LOADER_SMOKE=1` test EFI; the normal EFI does not include test image bytes. This is not a general Linux ELF loader and does not support relocations, dynamic linking, shared objects, `ET_EXEC`, demand paging or `execve`.

## 0.10.0 validation and next gates (historical snapshot)

Local workspace results:

- Clean default EFI build, host tests, malformed ELF parser/fixture tests, source/static validators, 47/47 Linux/Windows source-list parity, and Clang Static Analyzer (19 translation units) pass.
- Default and ELF-smoke EFI candidates both compile. Two clean default builds with the same local toolchain produce identical SHA-256.
- Local toolchain is Swift Clang/LLD 17.0.0. CI pins upstream LLVM 17.0.6; CI hash is the official artifact hash if the workflow runs. `TOOLCHAIN.txt` must accompany every EFI.
- QEMU/OVMF are not installed in this workspace, so no 0.10.4 boot or ELF runtime PASS is claimed. GitHub workflow is prepared but has not been pushed/triggered.

Before extending ELF support, run the exact-commit QEMU+OVMF gates: long clock accuracy; scheduler/IPC; three ring-3 variants; 1,000-cycle reaper and free-page baseline; H1/H2 fault injection; LaraFS two-boot persistence on a disposable NVMe image; and ELF smoke with the exact smoke EFI. Extend reaper/load tests to multi-page images, concurrent children, fault exits and mid-load rollback before adding broader ELF features.

## Safety and release rules

- NVMe/block writes remain disabled by default. Persistence tests use disposable virtual disks only.
- LaraFS v1 has no journal/COW or power-loss recovery. Two clean boots do not prove crash consistency.
- IOMMU-present systems fail closed until valid IOMMU domain mappings are implemented; do not bypass this.
- Every runtime acceptance record must include exact Git commit, EFI SHA-256, Clang/LLD versions, QEMU/OVMF configuration, serial/QEMU logs and test output. Cross-toolchain hashes are not directly comparable.

## 0.10.2 follow-up

The ELF loader now creates and owns its VMM address space before reading the dynamically selected user PML4 region, so an ELF can be the first user process. Spawn failures emit differentiated reasons. Scheduler capacity is 32 slots (VMM roots/process ownership remain limited to 16). The release gate includes the first-user-process ELF smoke and a quiet multi-page ELF 1,000-cycle reaper stress. Host/static gates pass; QEMU/OVMF runtime remains pending in the local workspace.


## 0.10.2 — ELF reaper baseline correction

- Reaper stress waits for every boot-created user-process ownership record to be reaped before warm-up and baseline capture.
- Every ELF stress child checks initialized RW data, first/last BSS zeroing, BSS write/readback, and state across syscall yield.
- Concurrent user process capacity is intentionally 16; 32 scheduler slots include kernel and desktop tasks.
- Exact QEMU+OVMF runtime acceptance must be repeated for the final 0.10.2 commit.


## Historical Task 1 — Prototype 0.10.4 clock retry gate

The clock/LAPIC trust test now retries up to three independent measurement windows before disabling NVMe. Every attempt is individually bounded and serial-logged. The user subsequently supplied a report of three consecutive successful `run_elf_reaper_stress_qemu.sh` runs on commit `a00aaa3`; the repo bundle used for 0.10.5 was verified to have that HEAD. The older 0.10.4 evidence folder records an earlier workspace where QEMU was unavailable, so this later user report is tracked as external evidence rather than locally reproduced.
