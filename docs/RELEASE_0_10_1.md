# LARATIVA OS Prototype 0.10.1 — Release Notes

## Scope

0.10.1 fixes the ELF first-process initialization order and adds explicit first-process and multi-page ELF reaper stress coverage. ELF support remains limited to static PIC x86-64 `ET_DYN`; this is not a general Linux ELF loader.

## Fixed and added

- Create the per-process VMM root and set `root_created` before asking the VMM for the dynamically selected user-region base. An ELF image can now be the first user address space after boot, without relying on demo ring-3 tasks to preselect the PML4 slot.
- Emit distinct `[ELF-FAIL]` diagnostics for invalid arguments, missing NX, full process-record table, parser rejection, root creation, user-region selection, PT_LOAD page allocation/mapping/copy, stack setup, scheduler capacity and rollback failures.
- Increase scheduler task slots from 8 to 32 for combined IPC, desktop, demo, smoke and stress configurations. Process ownership records and VMM user-space roots remain bounded at 16; this is an intentional maximum of 16 concurrent user processes. The 32 scheduler task slots also contain kernel/desktop tasks and do not mean 32 user processes.
- Add `LARATIVA_ELF_LOADER_FIRST=1`, which skips demo ring-3 creation and runs the ELF loader smoke as the first user process.
- Add a quiet static PIC multi-page ELF fixture with RX code and a two-page RW/BSS range. The opt-in stress worker performs 1,000 create/exit/reap cycles and requires free physical bytes to return to the post-warm-up baseline. In 0.10.2, boot-time processes are drained before warm-up and each ELF child verifies its RW/BSS mappings and syscall-yield state.
- Add `tools/run_elf_reaper_stress_qemu.sh` and require both first-process and ELF-reaper gates in the release orchestrator and GitHub Actions workflow. Linux and PowerShell build scripts expose matching options.

## Validation in this workspace

- 17 source/static validators: PASS. Build-source parity: 47/47 C/ASM paths match between `build.sh` and `build.ps1`.
- `bash tests/run_host_tests.sh`: PASS, including malformed ELF parser tests, first-process ordering contracts, generated multi-page ELF reaper fixture, and all existing subsystem host tests.
- `bash tools/analyze_m9_m14.sh`: PASS, 19 translation units, no diagnostics.
- Clean default EFI, first-user-process ELF smoke EFI, and ELF-reaper stress EFI configurations compile. The default EFI was restored as the active build and its USB copy is byte-identical.
- Shell syntax checks: PASS. The combined `bash tools/validate.sh` invocation completed its source/static stage but hit the workspace execution timeout during the host-test phase; the host suite completed PASS when run separately.
- Both new QEMU runners were attempted. They exit 2 before boot because `qemu-system-x86_64` is not installed in this workspace. OVMF, `/dev/kvm`, and PowerShell are also unavailable. No 0.10.1 runtime PASS is claimed locally.

## Capacity and test boundaries

The fixed scheduler table contains 32 task slots, while the process ownership table and VMM user-space root registry each remain limited to 16. The stress gate runs one child ELF at a time after a warm-up; it tests repeated reclamation, not 1,000 concurrent processes.

## Safety

Keep NVMe writes disabled by default. Use disposable virtual disks for write/persistence testing. LaraFS v1 has no journal/COW, metadata transactions or power-loss recovery. Hardware, SMP, IOMMU hardware mapping, Windows PowerShell execution and runtime acceptance remain unverified in this workspace.
