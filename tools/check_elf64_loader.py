#!/usr/bin/env python3
from pathlib import Path
root = Path(__file__).resolve().parents[1]
header = (root / "kernel/process/elf64.h").read_text()
parser = (root / "kernel/process/elf64.c").read_text()
process = (root / "kernel/process/process.c").read_text()
build_sh = (root / "build.sh").read_text()
build_ps = (root / "build.ps1").read_text()
tests = (root / "tests/run_host_tests.sh").read_text()
smoke_generator = (root / "tools/generate_elf_smoke_image.py").read_text()
smoke_runner = (root / "tools/run_elf64_loader_qemu.sh").read_text() if (root / "tools/run_elf64_loader_qemu.sh").exists() else ""
kernel = (root / "kernel/kernel.c").read_text()
checks = {
    "loader API is exposed": "larativa_process_spawn_elf" in (root / "kernel/process/process.h").read_text(),
    "ELF64 little-endian x86-64 static PIC ET_DYN only": all(x in parser for x in ("file[4] != 2u", "file[5] != 1u", "ELF_ET_DYN", "ELF_EM_X86_64")),
    "program header table bounds checked": "file_size - phoff" in parser and "ELF_PROGRAM_HEADER_SIZE" in parser,
    "file and memory sizes checked": "filesz > memsz" in parser and "filesz > file_size - offset" in parser,
    "biased VA overflow and user-slot bounds checked": "add_u64(LARATIVA_ELF64_LOAD_BIAS, vaddr" in parser and "add_u64(biased_vaddr, memsz" in parser and "maximum_segment_end" in parser,
    "PT_LOAD page ranges may not overlap": "page_start < prior->page_end" in parser,
    "W^X segments rejected": "(flags & LARATIVA_ELF64_PF_W) && (flags & LARATIVA_ELF64_PF_X)" in parser,
    "dynamic linking/interpreter and relocation sections rejected": "PT_DYNAMIC" in parser and "PT_INTERP" in parser and "section_type == 4u" in parser and "section_type == 9u" in parser,
    "entry must belong to file-backed executable segment": "entry - vaddr < filesz" in parser,
    "segment memory is zeroed before file copy": "zero_bytes((void *)(uintptr_t)page->physical_address, LARATIVA_PAGE_SIZE)" in process and "copy_elf_segment_bytes" in process,
    "stack is mapped RW and separate from executable PT_LOAD": "LARATIVA_ELF64_STACK_PAGES" in process and "LARATIVA_VM_USER | LARATIVA_VM_WRITE" in process,
    "all ELF pages have process ownership and rollback": "elf_pages" in process and "release_record_resources(record)" in process,
    "ELF parser source included in both builds": "kernel/process/elf64.c" in build_sh and "kernel\\process\\elf64.c" in build_ps,
    "malformed ELF host tests wired": "test_elf64_loader_host.c" in tests,
    "ELF loader runtime smoke is invoked during opted-in boot": "larativa_process_spawn_elf" in kernel and "LARATIVA_ELF_LOADER_SMOKE" in kernel,
    "runtime fixture verifies zeroed BSS": "BSS_CHECK_VA" in smoke_generator and "zeroed BSS verified" in smoke_generator,
    "QEMU runner requires actual user-mode success marker": "ELF64 loader PASS: RX/RW mappings and zeroed BSS verified" in smoke_runner,
    "smoke fixture is not in normal default EFI": 'if [[ "$ELF_LOADER_SMOKE" == "1" ]]' in build_sh and "if ($ElfLoaderSmoke -eq '1')" in build_ps,
    "generated smoke C source is confined to build/ rather than kernel/":
        '--c-output "$BUILD/elf_smoke_image.c"' in build_sh
        and "--c-output (Join-Path $Build 'elf_smoke_image.c')" in build_ps
        and "kernel/process/elf_smoke_image.c" not in build_sh
        and "kernel\\process\\elf_smoke_image.c" not in build_ps,
}
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "ELF64 loader source contract failed"
