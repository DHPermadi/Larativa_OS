#!/usr/bin/env python3
"""Static/source checks for LARATIVA OS M6. Does not claim firmware runtime validation."""
from pathlib import Path
import struct

root = Path(__file__).resolve().parents[1]
read = lambda name: (root / name).read_text()
block_h = read("kernel/storage/block.h")
block_c = read("kernel/storage/block.c")
larafs_h = read("kernel/fs/larafs.h")
larafs_c = read("kernel/fs/larafs.c")
tmpfs_h = read("kernel/fs/tmpfs.h")
tmpfs_c = read("kernel/fs/tmpfs.c")
vfs_h = read("kernel/fs/vfs.h")
vfs_c = read("kernel/fs/vfs.c")
service_h = read("kernel/services/service.h")
service_c = read("kernel/services/service.c")
image_tool = read("tools/mk_larafs_image.py")
kernel = read("kernel/kernel.c")
build = read("build.sh")
build_ps = read("build.ps1")

checks = {
    "block abstraction exposes read-only device geometry": all(x in block_h for x in ("read_only", "logical_block_size", "block_count")),
    "block abstraction exposes byte reads": "larativa_block_read_bytes" in block_h and "larativa_block_read_bytes" in block_c,
    "block layer routes through bounded NVMe read-one operation": "larativa_nvme_read_one(lba, g_bounce)" in block_c and "capacity - byte_offset" in block_c,
    "block layer prevents concurrent polling I/O": "g_io_busy" in block_c,
    "block writes remain disabled until explicit opt-in": all(x in block_h for x in ("larativa_block_set_write_enabled", "larativa_block_write_bytes", "larativa_block_flush")) and "Persistent writes remain disabled until explicit kernel opt-in" in block_h and "g_device.read_only = true" in block_c,
    "block writes perform read-modify-write and flush": all(x in block_c for x in ("larativa_nvme_write_one", "larativa_nvme_flush", "larativa_block_write_bytes")),
    "LARAFS custom magic and version": '"LARAFS1\\0"' in larafs_c and "LARAFS_VERSION 1u" in larafs_c,
    "LARAFS fixed 4096-byte blocks and 128-byte records": "LARATIVA_LARAFS_BLOCK_SIZE 4096u" in larafs_h and "sizeof(larafs_inode_t) == 128u" in larafs_c,
    "LARAFS superblock and inode CRC32 validation": "crc32(&checked, sizeof(checked))" in larafs_c and "crc32(&copy, sizeof(copy))" in larafs_c,
    "LARAFS verifies volume/table/extent bounds": all(x in larafs_c for x in ("data_start_block", "extent_end <= volume_blocks", "volume_bytes > device_bytes")),
    "LARAFS v1 supports bounded existing-file writes behind block opt-in": all(x in larafs_h for x in ("larativa_larafs_read", "larativa_larafs_write", "larativa_larafs_is_read_only")) and "larativa_block_write_bytes" in larafs_c,
    "tmpfs supports create/mkdir/read/write/unlink": all(x in tmpfs_h for x in ("larativa_tmpfs_create", "larativa_tmpfs_mkdir", "larativa_tmpfs_read", "larativa_tmpfs_write", "larativa_tmpfs_unlink")),
    "tmpfs bounds path depth and file size": "TMPFS_MAX_COMPONENTS 16u" in tmpfs_c and "LARATIVA_TMPFS_MAX_FILE_BYTES" in tmpfs_c,
    "tmpfs zeroes freed file pages": "zero_bytes((void *)(uintptr_t)node->data_physical, node->capacity)" in tmpfs_c,
    "tmpfs uses page allocator and returns pages on unlink": "larativa_phys_alloc_pages" in tmpfs_c and "larativa_phys_free_pages" in tmpfs_c,
    "VFS mounts persistent root with bounded write policy and /tmp writable": "larativa_larafs_is_read_only" in vfs_c and "larativa_larafs_write" in vfs_c and "larativa_tmpfs_write" in vfs_c,
    "VFS routes create/mkdir/unlink to tmpfs and writes to bounded persistent files": all(x in vfs_c for x in ("larativa_vfs_create", "larativa_vfs_mkdir", "larativa_vfs_write", "larativa_vfs_unlink", "larativa_larafs_write")) and "is_tmp_path(path" in vfs_c,
    "service manager tracks running/degraded/failed/blocked": all(x in service_h for x in ("LARATIVA_SERVICE_RUNNING", "LARATIVA_SERVICE_DEGRADED", "LARATIVA_SERVICE_FAILED", "LARATIVA_SERVICE_BLOCKED")),
    "service manager registers storage/filesystem/tmpfs/VFS/diagnostics": all(x in service_c for x in ('"storage"', '"larafs"', '"tmpfs"', '"vfs"', '"diagnostics"')),
    "offline image generator refuses device nodes and symlinks": "output.is_symlink()" in image_tool and "not output.is_file()" in image_tool,
    "kernel starts M6 services before scheduler": kernel.index("larativa_services_init()") < kernel.index("larativa_scheduler_start()"),
    "kernel banner identifies the independent x86-64 kernel without inferring a milestone from a stale version label": "Independent x86-64 kernel bring-up" in kernel,
    "Linux and Windows kernels are not linked": "kernel\\nt" not in build and "ntoskrnl" not in build and "vmlinux" not in build,
    "both build scripts include M6 modules": all(x in build for x in ("kernel/storage/block.c", "kernel/fs/larafs.c", "kernel/fs/tmpfs.c", "kernel/fs/vfs.c", "kernel/services/service.c")) and all(x in build_ps for x in ("kernel\\storage\\block.c", "kernel\\fs\\larafs.c", "kernel\\fs\\tmpfs.c", "kernel\\fs\\vfs.c", "kernel\\services\\service.c")),
}
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
assert all(checks.values()), "One or more M6 source checks failed"

binary = root / "build/BOOTX64.EFI"
assert binary.exists(), "EFI binary missing"
data = binary.read_bytes()
pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe+4] == b"PE\0\0"
coff = pe + 4
machine = struct.unpack_from("<H", data, coff)[0]
opt = coff + 20
magic = struct.unpack_from("<H", data, opt)[0]
assert machine == 0x8664 and magic == 0x20B
num_dirs = struct.unpack_from("<I", data, opt + 108)[0]
if num_dirs > 1:
    import_rva, import_size = struct.unpack_from("<II", data, opt + 108 + 4 + 8)
    assert import_rva == 0 and import_size == 0, "Unexpected external import directory"
print(f"PASS: EFI is AMD64 PE32+ with no external import directory ({len(data):,} bytes)")
print("NOTE: Source/build validation only. NVMe I/O, LARAFS media mounting, and scheduler-time service access require UEFI VM or hardware testing.")
