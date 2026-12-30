# LARATIVA OS — Current Status (Prototype 0.10.1)

Status membedakan source/build/host/static validation dari runtime QEMU/OVMF dan hardware acceptance. Tidak ada hasil runtime 0.10.1 yang diklaim tanpa log dari exact source commit dan exact EFI.

| Area | Source/host/static status | Runtime status / batas |
|---|---|---|
| UEFI/kernel entry | Clang/LLD EFI build PASS; default/first-ELF/ELF-reaper configurations compile | QEMU/OVMF tidak tersedia di workspace ini; boot 0.10.1 belum dijalankan di sini |
| M2–M3 descriptors/memory | GDT/TSS/IDT, allocator, VMM, mapping teardown dan guarded stack source/static PASS | Runtime memory/fault tests pending |
| M4 scheduler/IPC | 176-byte long-mode IRETQ frame; scheduler capacity 32 slots; source checks PASS | Exact 0.10.1 scheduler/IPC runtime pending |
| M5 ACPI/APIC/NVMe | FADT TMR_VAL_EXT width decode, PM timer fallback, triple sample, wrap-aware arithmetic, one-second normal boot and 15-second dedicated LAPIC cross-check, bounded NVMe waits, CID/quarantine host/static PASS | QEMU TCG clock and H1 fault-injection gates pending for exact 0.10.1; hardware belum diuji |
| M6 filesystem | LaraFS mount/read, bounded in-place write, block RMW/flush, host image persistence PASS | QEMU NVMe two-boot persistence pending; no journal/COW or power-loss recovery |
| M7/M8.5 desktop | GOP/software rendering, service-state UI, slash glyph regression PASS | Exact 0.10.1 desktop runtime pending; no GPU acceleration |
| M9 input | PS/2 IRQ1/IRQ12 via I/O APIC, event queue/wake and polling fallback source checks PASS | H2 QEMU IRQ injection pending |
| M10 user mode | Ring-3 demos, CR3/TSS, syscall, pointer validation, NX fail-closed, process ownership/reaper, bounded static PIC ELF64 ET_DYN loader; first-process ordering and ELF reaper stress source/host contracts PASS | First ELF without prior demo and 1,000 multi-page ELF reaper QEMU gates pending |
| M11 storage | NVMe CID/quarantine, deadline clock and CAP.TO, opt-in write/flush, bounded LaraFS writes | H1 fault injection and two-boot persistence QEMU gates pending; journal/recovery absent |
| M12 USB | HID boot parser, software xHCI transfer ring, desktop event adapter host tests PASS | No xHCI controller bring-up, enumeration, event ring, IRQ or hotplug |
| M13 network | DHCP/DNS parsers and limited TCP state host tests PASS | No NIC RX/TX driver, full TCP, TLS or HTTPS |
| M14+ DMA/audio | DMA allocator, IOMMU fail-closed and AC'97 BDL host/static PASS | No IOMMU domain support, audio streaming, Wi-Fi driver or GPU acceleration |

## Prototype 0.10.1 — ELF first-process and reaper fixes

- `larativa_process_spawn_elf()` parses the image, creates a VMM address space, marks root ownership, and only then reads the user-region base selected by `larativa_vmm_space_create()`. This removes the failure when ELF is the first user address space.
- Spawn failure logs identify argument/NX, process ownership capacity, parser, root creation/PML4 selection, user-region, PT_LOAD page allocation/mapping/copy, stack mapping, scheduler task capacity, and rollback failures.
- Scheduler task capacity is 32 slots. VMM user-space roots and process ownership records remain bounded at 16; this is not unlimited process capacity.
- `LARATIVA_ELF_LOADER_FIRST=1` compiles a QEMU gate that intentionally skips demo ring-3 processes, then requires the first ELF load and user-mode PASS marker.
- `LARATIVA_PROCESS_REAPER_ELF_STRESS=1` adds a quiet RX + two-page RW/BSS static PIC ELF that exits via syscall. Its stress worker runs 1,000 create/exit/reap cycles and compares free physical bytes against a post-warm-up baseline.

## Workspace verification

- `bash tests/run_host_tests.sh`: PASS, including the generated multi-page ELF reaper fixture and first-process source contracts.
- `bash tools/validate.sh`: source/static contracts PASS; this combined invocation hit the workspace command time limit during the host-test phase. The host suite completed PASS when run separately.
- `bash tools/analyze_m9_m14.sh`: PASS, 19 translation units, no diagnostics.
- `bash build.sh`: default EFI build PASS. Also compiled the first-user-process ELF smoke build and the combined ELF-reaper stress build.
- `python3 tools/check_build_source_parity.py`: 47/47 C/ASM source paths match between Linux and Windows build scripts. This is source-list parity, not proof of PowerShell execution.
- `bash tools/run_elf64_loader_qemu.sh`: attempted; exits 2 because `qemu-system-x86_64` is not installed. This runner now builds the ELF as the first user process.
- `bash tools/run_elf_reaper_stress_qemu.sh`: attempted; exits 2 because `qemu-system-x86_64` is not installed. The 1,000-cycle ELF runtime gate is not verified here.
- QEMU, OVMF, `/dev/kvm`, and PowerShell are not available in this workspace. GitHub Actions is configured but has not been pushed or triggered.

## Runtime acceptance required next

The exact-commit QEMU+OVMF release gate is `bash tools/validate_release_0_10.sh`. It requires the clock test, scheduler/IPC baseline, ring-3 variants, demo reaper, H1 timeout/bad-CID injection, H2 IRQ fallback, LaraFS two-boot persistence, ELF as first user process, and 1,000 multi-page ELF reaper cycles. The workflow `.github/workflows/larativa-0-10-runtime.yml` pins Clang/LLD 17.0.6, installs QEMU/OVMF, runs the release gate, and uploads logs. It has not been pushed or triggered from this workspace.

NVMe write tests must use disposable virtual disks only. LaraFS v1 has no journal/COW, metadata transactions or power-loss recovery; clean two-boot persistence does not prove crash consistency. Hardware, SMP, IOMMU hardware mapping, power-failure recovery, and Windows PowerShell execution remain untested.
