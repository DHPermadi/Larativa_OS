# Independent Review Brief — LARATIVA OS 0.10.5 / Task 2

Review the exact commit recorded in `release_evidence/0_10_5/COMMIT.txt`. This change adds a VFS-backed route into the existing restricted static PIC ELF64 loader and an opt-in LaraFS two-boot test.

## High-priority review targets

1. `kernel/process/elf_vfs.c`: verify the 1 MiB upper bound, regular-file/path checks, full-file read-before-parse ordering, short-read rejection, inode/size revalidation, page-count arithmetic and common cleanup on all paths.
2. Process ownership: verify `larativa_process_spawn_elf()` copies every needed RX/RW/BSS byte into process-owned pages before the transient source buffer is freed. Confirm task execution cannot observe the temporary buffer.
3. LaraFS test boot ordering in `kernel/kernel.c`: boot 1 must only persist/flush/read back the preallocated file and must not launch it. Boot 2 must confirm the exact bytes from disk and then call the VFS loader.
4. `tools/run_larafs_elf_reboot_qemu.sh`: verify two separate QEMU+OVMF invocations reuse the exact same disposable NVMe image and require both phase-specific markers, the temp-buffer release marker and ring-3 success marker.
5. Build/CI parity: verify Linux/Windows source lists and the explicit `LARATIVA_LARAFS_ELF_REBOOT_TEST` flag/manifest match.

## Required commands

```bash
bash build.sh
LARATIVA_ELF_LOADER_SMOKE=1 LARATIVA_LARAFS_ELF_REBOOT_TEST=1 bash build.sh
bash tests/run_host_tests.sh
python3 tools/check_elf_vfs_loader.py
python3 tools/check_build_source_parity.py
python3 tools/check_runtime_fault_gates.py
bash tools/analyze_m9_m14.sh
bash tools/run_larafs_elf_reboot_qemu.sh
```

## Runtime acceptance checklist

- Boot 1: exact fixture is written to `/BIN/ELFSMOKE.ELF`, the block flush succeeds, exact readback succeeds, and no user-mode ELF success marker appears.
- Boot 2: the same disk is reused, fixture bytes are verified, VFS spawn succeeds, the temporary file buffer release marker appears, and `[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.` appears.
- Both boots: normal clock PASS marker, no panic/fatal/ELF-VFS-FAULT marker.
- Attach exact Git commit, EFI SHA-256, `TOOLCHAIN.txt`, QEMU/OVMF versions/configuration and both serial/QEMU logs.

LaraFS v1 has fixed extents and no journal/COW or power-loss recovery. Use only the generated disposable virtual disk. Do not infer runtime acceptance from source, host tests or an EFI build.
