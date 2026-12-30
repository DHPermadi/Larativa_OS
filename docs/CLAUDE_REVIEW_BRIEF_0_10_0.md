# LARATIVA OS Prototype 0.10.0 — Independent ELF64 Loader Review

Please review this exact source tree and, where QEMU/OVMF is available, boot the exact ELF smoke EFI whose SHA-256 is in the release manifest. Do not treat host/parser/static checks as runtime acceptance.

## Scope

The initial loader is intentionally limited to **little-endian AMD64 static position-independent ELF64 `ET_DYN`** images using a fixed load bias. It is not a general Linux ELF loader.

Unsupported: `ET_EXEC`, relocations (`SHT_REL`/`SHT_RELA`), `PT_INTERP`, `PT_DYNAMIC`, dynamic linking, shared objects, TLS, executable GNU stack, `execve` arguments/environment, demand paging, `mmap`, and Linux ABI compatibility.

## Critical files

- `kernel/process/elf64.c`, `kernel/process/elf64.h`: binary parsing and load plan validation.
- `kernel/process/process.c`, `kernel/process/process.h`: segment allocation/copy, page permissions, stack/guard, ownership, rollback and reaper integration.
- `kernel/mm/vmm.c`, `kernel/mm/user_layout.h`: dynamic user PML4 slot and per-process page-table operations.
- `kernel/sched/scheduler.c`, `kernel/syscall/syscall.c`: CPL3 task entry, context switch, syscall/exit.
- `kernel/process/elf_smoke_image.c`, `kernel/process/elf_smoke_image.h`, `tools/generate_elf_smoke_image.py`: generated runtime fixture.
- `tests/test_elf64_loader_host.c`, `tests/test_elf64_smoke_image_host.c`: malformed-input and valid-fixture host tests.
- `tools/run_elf64_loader_qemu.sh`: QEMU/OVMF runtime acceptance.
- `tools/validate_release_0_10.sh`, `.github/workflows/larativa-0-10-runtime.yml`: exact release gate and pinned CI.

## Review questions

1. Are all ELF header, program-header, section-header and segment bounds checked without integer overflow?
2. Is the fixed load bias valid for every accepted `p_align`, and are every segment/page address kept inside the selected user PML4 slot?
3. Can the loader accept any overlapping page, permission merge, W+X page, supervisor mapping, executable stack, or non-file-backed entry?
4. Are physical pages zeroed before copy; is BSS guaranteed zero; are RX and RW/NX permissions applied at page granularity?
5. Does every failure point unwind mappings, page-table pages, data pages, stack and task slot, including a failure halfway through a multi-page segment?
6. Is the image source buffer lifetime safe for the copy path? Does any code path retain a pointer into a transient input buffer?
7. Is the initial stack layout and Microsoft x64 syscall/entry ABI correct for the current kernel contract?
8. Are unsupported ELF features rejected explicitly rather than silently ignored?
9. Does the runtime smoke actually enter CPL3, execute RX code, read multi-page BSS as zero, write only via syscall, exit, and reclaim all pages?
10. Extend process/reaper tests to multi-page images, multiple simultaneous children, fault-terminated processes, and allocation/mapping failures at every load stage.

## Local evidence and limitations

- Default EFI and separate ELF smoke EFI both build locally.
- Host tests, static checks, Linux/Windows source-list parity (46 C/ASM source paths), and Clang Static Analyzer have been run separately.
- The default EFI deliberately excludes the smoke fixture; only the `LARATIVA_ELF_LOADER_SMOKE=1` build includes it.
- Local toolchain is Swift Clang 17.0.0 / LLD 17.0.0. The GitHub Actions workflow pins upstream Clang/LLD 17.0.6. Compare hashes only with the manifest for the exact toolchain/build.
- QEMU and OVMF are unavailable in the local workspace. The ELF QEMU runner has been attempted and reports the missing QEMU binary; no ELF runtime PASS is claimed locally.
- NVMe/block writes remain disabled by default. Persistence testing must use disposable virtual disks. LaraFS v1 has no journal or power-loss recovery.

## Required Claude response

Return findings as Critical/High/Medium/Low with exact file/function and a reproducible test. Separate confirmed defects, design risks, and runtime evidence gaps. State whether the current bounded `ET_DYN` loader is safe to continue testing in QEMU, and list the additional tests required before widening ELF support. Do not infer hardware readiness from QEMU success.
