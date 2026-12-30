# LARATIVA OS — M6 Filesystem & System Services

## Scope and verified state

M6 adds an original on-disk format called **LARAFS v1**, a read-only block abstraction over the existing NVMe one-block reader, a volatile writable tmpfs, a small VFS namespace, and a boot-time internal service registry.

Verified in this environment:

- Clang 17 + LLD freestanding EFI build with `-Wall -Wextra -Werror`.
- Static validators for M2 through M6.
- Host tests for LARAFS mount/lookup/list/read and corrupt-inode rejection.
- Host tests for tmpfs create/mkdir/read/write/list/unlink and non-empty-directory protection.
- Host tests for VFS `/tmp` routing and persistent-path write denial; block-service cross-sector byte reads and bounds.
- Clang Static Analyzer run for the five new M6 C modules without diagnostics.

Not verified here: UEFI firmware execution, physical NVMe reads, APIC scheduler interaction during storage, or mounting the generated image on a real NVMe controller. This environment does not contain QEMU/OVMF.

## 1. Storage block service

Files: `kernel/storage/block.h`, `kernel/storage/block.c`.

The service registers the first ready NVMe namespace as a read-only block device. It allocates one page-aligned DMA bounce page, calls the existing `larativa_nvme_read_one()` operation, and copies requested byte ranges from that page into caller buffers. This permits unaligned byte reads and reads spanning logical blocks while keeping the NVMe DMA destination aligned.

Properties:

- Geometry: logical block size and namespace capacity are inherited from NVMe Identify Namespace.
- I/O: polling, one logical block command at a time.
- Re-entrancy: a busy flag rejects concurrent/re-entrant calls; no block I/O lock or async queue is claimed.
- Policy: block writes and formatting are not exposed by the kernel API.
- Device optionality: if NVMe is absent, the OS can continue with tmpfs; the storage service is reported DEGRADED.

The underlying NVMe implementation still has the M5 limitations: one namespace/controller, one-block read command, no PRP list, no MSI/MSI-X, no IOMMU mapping. When ACPI DMAR/IVRS is detected, the existing driver refuses DMA.

## 2. Original on-disk format: LARAFS v1

LARAFS is a simple fixed-4096-byte-block, extent-based format. M6 mounts it read-only. The volume is expected at the start of the raw block namespace; partition-table parsing is not implemented yet.

### Layout

| Filesystem block | Purpose |
|---:|---|
| 0 | Reserved / boot area |
| 1 | 128-byte superblock at byte offset 4096; remainder of block reserved |
| 2..N | Contiguous inode table (128-byte records) |
| `data_start_block`.. | File extents |

All integer fields are little-endian. The architecture target is x86-64. CRC is CRC-32/IEEE (polynomial `0xEDB88320`, reflected, initial/final XOR `0xFFFFFFFF`).

### Superblock (128 bytes)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 8 | Magic `LARAFS1\0` |
| 8 | 4 | Version, currently 1 |
| 12 | 4 | Header size, 128 |
| 16 | 4 | Filesystem block size, 4096 |
| 20 | 4 | Flags, currently 0 |
| 24 | 8 | Volume blocks |
| 32 | 8 | Inode-table start block |
| 40 | 4 | Inode count (1..256 in M6) |
| 44 | 4 | Inode record size, 128 |
| 48 | 8 | First data block |
| 56 | 8 | Root inode ID (1) |
| 64 | 16 | Volume ID |
| 80 | 32 | Label, NUL-padded UTF-8/ASCII |
| 112 | 4 | CRC-32 of the 128-byte superblock with this field zeroed |
| 116 | 12 | Reserved, zero for v1 |

### Inode record (128 bytes)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 8 | Inode ID; nonzero and unique |
| 8 | 8 | Parent inode ID |
| 16 | 8 | File size in bytes |
| 24 | 8 | First filesystem block of extent |
| 32 | 8 | Extent length in blocks |
| 40 | 4 | Flags: directory `1`, regular file `2` |
| 44 | 4 | Mode bits (stored; permission enforcement is not implemented) |
| 48 | 64 | NUL-terminated name; root name is `/`; other names cannot contain slash or `..` |
| 112 | 4 | CRC-32 of the complete inode record with this field zeroed |
| 116 | 12 | Reserved, zero for v1 |

M6 mount validation checks the superblock and inode CRCs, header/version/record sizes, device capacity, inode-table bounds, unique inode IDs, parent-directory existence, reachability (rejecting orphan/cyclic nodes), duplicate sibling names, and file-extent bounds/overlap. Files are stored in one contiguous extent each; fragmentation, hard links, symlinks, journaling, compression, encryption, ACL enforcement, and on-disk mutation are not implemented.

### Reader API

`larativa_larafs_mount()` validates and mounts a LARAFS volume. `stat`, `list`, and `read` resolve absolute paths. Reads are bounded by inode file size and block-device capacity. There is deliberately no `larativa_larafs_write`, create, unlink, or in-kernel format API in M6.

## 3. tmpfs

Files: `kernel/fs/tmpfs.h`, `kernel/fs/tmpfs.c`.

tmpfs is a RAM-only filesystem for writable runtime state. It supports directories and regular files, path lookup, stat/list, read, create, mkdir, write (including sparse zero-filled gaps), and unlink of files/empty directories.

- Maximum metadata nodes: 128.
- Maximum components per path: 16.
- Maximum file size: 1 MiB.
- File data uses the M3 physical page allocator; growth allocates a new run, copies existing data, and releases the previous run.
- All contents are volatile and lost at shutdown. This is not a persistent disk write path.

## 4. VFS namespace

Files: `kernel/fs/vfs.h`, `kernel/fs/vfs.c`.

- `/` is a synthetic namespace root.
- `/tmp` is writable tmpfs.
- Other absolute paths are resolved against the LARAFS root when a valid LARAFS volume is mounted.
- When LARAFS is not present or invalid, `/tmp` remains available and persistent-root reads return unavailable.
- Mutating operations (`create`, `mkdir`, `write`, `unlink`) are routed only to `/tmp`. Any persistent path mutation is rejected.
- Mount prefix dispatch is static in M6; dynamic mount/unmount and file handles are future work.

## 5. Internal service manager

Files: `kernel/services/service.h`, `kernel/services/service.c`.

Boot-time services are started in dependency order:

1. `storage` — registers the read-only block device if NVMe is ready.
2. `larafs` — attempts optional persistent read-only mount.
3. `tmpfs` — initializes volatile writable storage.
4. `vfs` — publishes `/` and `/tmp` namespace.
5. `diagnostics` — exposes service status reporting.

States: STOPPED, STARTING, RUNNING, DEGRADED, FAILED, BLOCKED. Missing optional NVMe/LARAFS media leaves the service DEGRADED, not fatal, so the kernel can continue with tmpfs. This is a boot-time service registry; runtime service control, restart policies, user-mode services, IPC endpoints and privilege separation remain future work.

## Build and test

```bash
./build.sh
./tools/validate.sh
./tests/run_host_tests.sh
python3 ./tools/mk_larafs_image.py --output build/LARAFS_TEST_IMAGE.img --size-mib 2
```

`mk_larafs_image.py` creates a disposable regular-file image for a future isolated VM test. It does not open, format, or write physical disks. The kernel currently expects a raw LARAFS volume at namespace byte offset zero, not inside a partition.

For hardware/VM bring-up, attach only a disposable test image to an isolated UEFI VM, capture COM1 output, and verify the mount/read path. Do not test initial storage bring-up against a primary disk or irreplaceable data.

## Deliberate non-goals for M6

- No persistent on-disk write, create, delete, format, or partition operation.
- No boot from LARAFS yet; the UEFI loader still loads the EFI image.
- No SATA/AHCI, USB mass storage, virtio-blk, or eMMC driver.
- No process/user-mode service isolation; all M6 service code executes in ring 0.
- No filesystem journal or crash recovery.
