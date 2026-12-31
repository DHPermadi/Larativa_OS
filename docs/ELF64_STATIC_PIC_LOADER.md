# LARATIVA OS 0.10.0 — Static PIC ELF64 loader

## Supported image contract

The first loader accepts only little-endian ELF64 x86-64 `ET_DYN` images that are position-independent and require no dynamic linker or relocations. The fixed load-bias is `0x100000`, relative to a dynamically selected user PML4 region.

It rejects `ET_EXEC`, `PT_INTERP`, `PT_DYNAMIC`, TLS, GNU executable stack, unknown program-header types, SHT_REL/SHT_RELA, SHT_DYNAMIC, SHT_DYNSYM, W+X segments, overlapping page ranges, invalid file ranges, integer overflow, out-of-slot mappings, and entry points outside file-backed executable bytes. `p_align` must be a power of two compatible with the fixed load-bias.

Each PT_LOAD range gets separately owned physical pages. Pages are zeroed before file bytes are copied, so the memory tail (BSS) is zero-filled. Text is mapped USER+EXEC, data USER+WRITE (NX), and the process stack is USER+WRITE (NX) with one unmapped guard page. All allocations/mappings are tracked so partial failures can unmap, destroy the process address space, and free the corresponding pages.

## Smoke fixture

`tools/generate_elf_smoke_image.py` generates an ELF64 ET_DYN fixture with one RX segment, one RW segment, and two pages of BSS. It checks a BSS qword from ring 3 using the normal syscall ABI and writes a PASS marker only when it is zero. It is included in the EFI only when `LARATIVA_ELF_LOADER_SMOKE=1`. The normal default EFI does not include this test image.

Run the QEMU test using `bash tools/run_elf64_loader_qemu.sh`. It requires QEMU, OVMF_CODE and OVMF_VARS. Expected runtime evidence includes the loader registration marker, the smoke task scheduling marker, and `[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.` No such runtime result is claimed until the command is run and its serial/QEMU logs are retained.

## Not yet supported

No relocations, dynamic linking, shared objects, `ET_EXEC`, process arguments/environment, ELF TLS, demand paging, `mmap`, general `execve`, or Linux ABI compatibility. The 0.10.2 reaper fixture checks initialized RW data, zeroed BSS at both ends of a two-page range, writes/readbacks those pages, performs a syscall yield, and verifies state before exit on every sequential stress child. Still required before treating the loader as complete: concurrent-child stress, fault-terminated ELF stress, mid-load failure injection in QEMU, and exact-commit runtime acceptance. Concurrent user processes are intentionally capped at 16 by the process ownership table and VMM user-space root registry.
