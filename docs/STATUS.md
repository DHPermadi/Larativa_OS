# LARATIVA OS — Current Status (Prototype 0.10.7)

Status membedakan source/build/host/static validation dari runtime QEMU/OVMF dan hardware acceptance. Task 1 dilaporkan pengguna lulus tiga boot pada commit `a00aaa3c7010eb8a0800d9982d31d5e41f8c5463`. Task 2 release gate QEMU/OVMF lulus pada run #8 (`52996022066`, commit workflow `229d924`), termasuk LaraFS persistence dua boot dan ELF ring-3 dari VFS. Task 2 bukan bagian dari acceptance M10 baru pada Prototype 0.10.7.

## Prototype 0.10.7 — M10 ring-3 memory-boundary hardening

- Source scope: inherited PML4 effective-USER mapping audit, supervisor-only generic VMM mapping API, process-private USER mapping/protection API, effective ancestor permission calculation, and consistent ring-3 security fault events.
- Opt-in adversarial ring-3 fixtures cover kernel read/write, cross-process page read/write, port I/O, MMIO read, and WRITE pointer NULL/unmapped/overflow/cross-page cases.
- Runtime acceptance is pending until the exact 0.10.7 EFI completes the dedicated QEMU/OVMF workflow. Do not mark source or runtime PASS based only on the implementation commit.
- ELF loader and LaraFS host regressions, desktop QEMU smoke, and per-fixture fault/event/canary checks are required by the dedicated workflow.
- File permissions, application capabilities, IOMMU/DMA isolation, Secure Boot and physical-hardware security are out of scope.

| Area | Source/host/static status | Runtime status / batas |
|---|---|---|
| UEFI/kernel entry | Clang/LLD EFI build PASS; default/first-ELF/ELF-reaper configurations compile | QEMU/OVMF tidak tersedia di workspace ini; Task 2 two-boot gate belum dijalankan di sini |
| M2–M3 descriptors/memory | GDT/TSS/IDT, allocator, VMM, mapping teardown dan guarded stack source/static PASS | Runtime memory/fault tests pending |
| M4 scheduler/IPC | 176-byte long-mode IRETQ frame; scheduler capacity 32 total slots (16 concurrent user processes maximum); source checks PASS | Scheduler/IPC QEMU runtime not independently verified in this workspace |
| M5 ACPI/APIC/NVMe | FADT TMR_VAL_EXT width decode, PM timer fallback, triple sample, wrap-aware arithmetic, one-second normal boot and 15-second dedicated LAPIC cross-check (up to three independent attempts), bounded NVMe waits, CID/quarantine host/static PASS | Task 1 clock/reaper PASS dilaporkan pengguna; H1 and remaining inherited QEMU gates not independently run here; hardware belum diuji |
| M6 filesystem | LaraFS mount/read, bounded in-place write, block RMW/flush, host image persistence PASS | Task 2 ELF LaraFS two-boot QEMU gate pending; no journal/COW or power-loss recovery |
| M7/M8.5 desktop | GOP/software rendering, service-state UI, slash glyph regression PASS | Desktop QEMU runtime pending; no GPU acceleration |
| M9 input | PS/2 IRQ1/IRQ12 via I/O APIC, event queue/wake and polling fallback source checks PASS | H2 QEMU IRQ injection pending |
| M10 user mode | Prototype 0.10.7 adds inherited effective-USER mapping audit, supervisor-only generic VMM APIs, private USER map/protect APIs, effective U/S/RW/NX calculation and `[SECURITY]` fault/denial events; existing ring-3/ELF foundations retained | Dedicated 0.10.7 negative-test QEMU/OVMF gate pending; no hardware, file-permission, IOMMU/DMA or Secure Boot PASS |
| M11 storage | NVMe CID/quarantine, deadline clock and CAP.TO, opt-in write/flush, bounded LaraFS writes | H1 fault injection and Task 2 two-boot QEMU gates pending; journal/recovery absent |
| M12 USB | HID boot parser, software xHCI transfer ring, desktop event adapter host tests PASS | No xHCI controller bring-up, enumeration, event ring, IRQ or hotplug |
| M13 network | DHCP/DNS parsers and limited TCP state host tests PASS | No NIC RX/TX driver, full TCP, TLS or HTTPS |
| M14+ DMA/audio | DMA allocator, IOMMU fail-closed and AC'97 BDL host/static PASS | No IOMMU domain support, audio streaming, Wi-Fi driver or GPU acceleration |

## Prototype 0.10.5 — Task 2 implementation status

- `larativa_process_spawn_elf_from_vfs()` limits file size to 1 MiB, validates regular-file metadata, reads the entire file before parsing, and rechecks inode/size after the read.
- Short/truncated reads and VFS failures fail closed; the temporary kernel buffer is released through a shared cleanup path.
- Host regressions pass for valid, missing, truncated, oversized, non-ELF, directory, I/O-error, inode-replacement, allocation-failure and invalid-path inputs.
- The new two-boot QEMU gate and CI workflow are implemented. QEMU/OVMF are unavailable in this workspace, so boot-1 write/flush and boot-2 execution are NOT RUN here; no Task 2 runtime PASS is claimed.

## Inherited 0.10.1 — ELF first-process and reaper fixes

- `larativa_process_spawn_elf()` parses the image, creates a VMM address space, marks root ownership, and only then reads the user-region base selected by `larativa_vmm_space_create()`. This removes the failure when ELF is the first user address space.
- Spawn failure logs identify argument/NX, process ownership capacity, parser, root creation/PML4 selection, user-region, PT_LOAD page allocation/mapping/copy, stack mapping, scheduler task capacity, and rollback failures.
- Scheduler task capacity is 32 slots. VMM user-space roots and process ownership records remain bounded at 16; this is not unlimited process capacity.
- `LARATIVA_ELF_LOADER_FIRST=1` compiles a QEMU gate that intentionally skips demo ring-3 processes, then requires the first ELF load and user-mode PASS marker.
- `LARATIVA_PROCESS_REAPER_ELF_STRESS=1` adds an RX + two-page RW/BSS static PIC ELF. In 0.10.3 the stress worker first drains all boot-created process ownership records and pre-stress scheduler task resources, then warms up, captures baseline only after warm-up reap, and runs 1,000 create/exit/reap cycles. Each child checks initialized RW data, zeroed BSS, BSS writes/readbacks, and state across syscall yield; the runner rejects per-child fault markers.

## Workspace verification

- `bash tests/run_host_tests.sh`: PASS, including the generated multi-page ELF reaper fixture and first-process source contracts.
- `bash tools/validate.sh`: combined invocation exceeded the workspace command limit before returning; focused source/static checks and `bash tests/run_host_tests.sh` completed PASS when run independently.
- `clang --analyze` for the changed `kernel/arch/x86_64/apic.c`: PASS. Full `bash tools/analyze_m9_m14.sh` was attempted but timed out after five translation units; aggregate result is INCOMPLETE.
- `bash build.sh`: default EFI build PASS. Also compiled the first-user-process ELF smoke build and the combined ELF-reaper stress build.
- `python3 tools/check_build_source_parity.py`: 48/48 C/ASM source paths match between Linux and Windows build scripts. This is source-list parity, not proof of PowerShell execution.
- `bash tools/run_elf64_loader_qemu.sh`: attempted; exits 2 because `qemu-system-x86_64` is not installed. This runner now builds the ELF as the first user process.
- `bash tools/run_elf_reaper_stress_qemu.sh`: attempted; exits 2 because `qemu-system-x86_64` is not installed. The 1,000-cycle ELF runtime gate with corrected boot-process drain and per-child RW/BSS checks is not verified here.
- QEMU, OVMF, `/dev/kvm`, and PowerShell are not available in this workspace. GitHub Actions is configured but has not been pushed or triggered.

## Runtime acceptance required next

The exact-commit QEMU+OVMF release gate is `bash tools/validate_release_0_10.sh`. It requires the clock test, scheduler/IPC baseline, ring-3 variants, demo reaper, H1 timeout/bad-CID injection, H2 IRQ fallback, LaraFS two-boot persistence, ELF as first user process, the new LaraFS-to-VFS ELF two-boot execution gate, and 1,000 multi-page ELF reaper cycles. The workflow `.github/workflows/larativa-0-10-5-runtime.yml` pins Clang/LLD 17.0.6, installs QEMU/OVMF, runs the release gate, and uploads logs. It has not been pushed or triggered from this workspace.

NVMe write tests must use disposable virtual disks only. LaraFS v1 has no journal/COW, metadata transactions or power-loss recovery; clean two-boot persistence does not prove crash consistency. Hardware, SMP, IOMMU hardware mapping, power-failure recovery, and Windows PowerShell execution remain untested.

## Inherited Prototype 0.10.3 — Complete boot-task drain before ELF reaper baseline

- Wait for all boot-created ownership records to clear.
- Wait for each pre-stress user/dead/reaping scheduler task to be fully reaped and its slot to return to `TASK_UNUSED`.
- Only then create/reap warm-up and capture the free-page baseline.
- Runner requires the scheduler-resource-drain marker.
- The rest of the 1,000-cycle ELF fixture behavior is unchanged from 0.10.2.

## Prototype 0.10.2 — Reaper baseline and per-process verification

- Reaper stress waits for every boot-created user process ownership record to be cleared before warm-up; it then verifies the warm-up record is cleared before sampling free-page baseline.
- The drain has a tick deadline and yield watchdog. Failure is explicit.
- Each stress ELF checks initialized RW bytes, zeroed BSS on both pages, writes/readbacks, and persistence across a syscall yield before exiting. The QEMU runner rejects the per-process `[ELF-REAPER-FAIL]` marker.
- Concurrent user-process capacity is intentionally 16 (process ownership records and VMM roots). The scheduler has 32 total task slots, including kernel/desktop tasks.
- Runtime QEMU/OVMF must be rerun on the exact final commit; no runtime PASS is claimed from this workspace.


## Prototype 0.10.4 — Clock validation retries for Task 1

- The normal one-second clock/LAPIC comparison is performed in up to three independent attempts.
- A failed sample is logged with attempt ordinal, source, elapsed time, LAPIC tick count, expected time, spin count, result, and reason.
- NVMe remains eligible only after one attempt passes; it remains disabled if all three attempts fail.
- Every attempt retains both the monotonic deadline and hard spin-count watchdog.
- This release changes Task 1 clock-gate behavior only; Task 2 and later tasks remain unstarted.
- Local workspace QEMU/OVMF runtime is NOT RUN; three consecutive QEMU stress passes remain required.
