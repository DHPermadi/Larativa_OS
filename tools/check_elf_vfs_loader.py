#!/usr/bin/env python3
"""Check source contracts for bounded LaraFS/VFS ELF loading and reboot acceptance."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
loader = (ROOT / "kernel/process/elf_vfs.c").read_text()
header = (ROOT / "kernel/process/elf_vfs.h").read_text()
kernel = (ROOT / "kernel/kernel.c").read_text()
runner = (ROOT / "tools/run_larafs_elf_reboot_qemu.sh").read_text()
image_tool = (ROOT / "tools/mk_larafs_image.py").read_text()

checks = {
    "VFS ELF file limit is 1 MiB": "LARATIVA_ELF_VFS_MAX_FILE_SIZE (1024ULL * 1024ULL)" in header,
    "file stat and regular-file validation precede allocation": loader.index("larativa_vfs_stat(path, &entry)") < loader.index("larativa_phys_alloc_pages") and "entry.type != LARATIVA_FS_NODE_FILE" in loader,
    "empty and oversized files are rejected before allocation": loader.index("entry.size == 0u") < loader.index("larativa_phys_alloc_pages") and loader.index("entry.size > LARATIVA_ELF_VFS_MAX_FILE_SIZE") < loader.index("larativa_phys_alloc_pages"),
    "the whole advertised file is read before ELF parser/spawn": loader.index("bytes_read != image_bytes") < loader.index("larativa_process_spawn_elf("),
    "short and failed reads are rejected": "!larativa_vfs_read(" in loader and "bytes_read != image_bytes" in loader,
    "inode and size are revalidated after read": "verify_entry.inode != entry.inode" in loader and "verify_entry.size != image_bytes" in loader,
    "temporary pages are freed from a common cleanup path": "cleanup:" in loader and "larativa_phys_free_pages(image_physical, image_pages)" in loader,
    "host tests cover requested negative cases": all(x in (ROOT / "tests/test_elf_vfs_loader_host.c").read_text() for x in ("file_exists = false", "available_size = sizeof(file_data) / 2u", "LARATIVA_ELF_VFS_MAX_FILE_SIZE + 1u", "file_data[0] = 0")),
    "boot test writes, flushes, reads back and then executes only after reboot": all(x in kernel for x in ("larativa_larafs_write(\"/BIN/ELFSMOKE.ELF\"", "larativa_block_flush()", "g_larafs_elf_ready_after_reboot", "larativa_process_spawn_elf_from_vfs")),
    "image generator has a preallocated persistent ELF path": all(x in image_tool for x in ("--elf-file", "ELFSMOKE.ELF", "bin_directory")),
    "empty VFS files are tested before allocating a buffer": "reported_size = 0u" in (ROOT / "tests/test_elf_vfs_loader_host.c").read_text(),
    "QEMU runner uses one disposable disk across two distinct boots": all(x in runner for x in ("IMAGE=\"$OUT/larafs-elf-persistent-test.img\"", "run_boot first", "run_boot second", "same disposable disk", "ELF64 loader PASS")),
}
failed = []
for label, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + label)
    if not passed:
        failed.append(label)
if failed:
    raise SystemExit(1)
print(f"PASS: {len(checks)} VFS/LaraFS ELF-loading contracts")
