#!/usr/bin/env python3
"""Create a disposable raw LARAFS v1 test image; never opens physical disks."""
from __future__ import annotations
import argparse
import pathlib
import struct
import zlib

BLOCK = 4096
SB_OFFSET = BLOCK
INODE_TABLE_BLOCK = 2
DATA_START_BLOCK = 4
ROOT_DIRECTORY = 1
FILE_INODE = 2
DIR_FLAG = 1
FILE_FLAG = 2


def inode_record(inode: int, parent: int, size: int, extent_start: int,
                 extent_blocks: int, flags: int, mode: int, name: str) -> bytes:
    encoded = name.encode("utf-8")
    if len(encoded) > 63 or (name != "/" and (b"/" in encoded or b"\\" in encoded)):
        raise ValueError(f"invalid inode name: {name!r}")
    record = bytearray(128)
    struct.pack_into("<QQQQQII64sI12s", record, 0,
                     inode, parent, size, extent_start, extent_blocks,
                     flags, mode, encoded.ljust(64, b"\0"), 0, bytes(12))
    checksum = zlib.crc32(record) & 0xFFFFFFFF
    struct.pack_into("<I", record, 112, checksum)
    return bytes(record)


def create_image(output: pathlib.Path, size_mib: int, elf_file: pathlib.Path | None = None) -> None:
    if size_mib < 1 or size_mib > 256:
        raise ValueError("size-mib must be between 1 and 256")
    volume_bytes = size_mib * 1024 * 1024
    if volume_bytes % BLOCK:
        raise ValueError("image size must align to 4096 bytes")
    volume_blocks = volume_bytes // BLOCK
    if volume_blocks <= DATA_START_BLOCK:
        raise ValueError("volume is too small")

    image = bytearray(volume_bytes)
    elf_bytes = elf_file.read_bytes() if elf_file is not None else None
    if elf_bytes is not None and (len(elf_bytes) < 64 or len(elf_bytes) > 1024 * 1024 or not elf_bytes.startswith(b"\x7fELF")):
        raise ValueError("--elf-file must be an ELF file between 64 bytes and 1 MiB")
    welcome = (
        "LARATIVA OS — LARAFS v1 test volume\n"
        "This image is disposable test data.\n"
        "The kernel mount path is read-only in M6.\n"
    ).encode("utf-8")
    readme_blocks = (len(welcome) + BLOCK - 1) // BLOCK
    elf_start_block = DATA_START_BLOCK + readme_blocks
    elf_blocks = ((len(elf_bytes) + BLOCK - 1) // BLOCK) if elf_bytes is not None else 0
    inode_count = 4 if elf_bytes is not None else 2

    sb = bytearray(128)
    struct.pack_into(
        "<8sIIIIQQIIQQ16s32sI12s", sb, 0,
        b"LARAFS1\0", 1, 128, BLOCK, 0,
        volume_blocks, INODE_TABLE_BLOCK, inode_count, 128,
        DATA_START_BLOCK, ROOT_DIRECTORY,
        b"LARATIVA-M6-TEST".ljust(16, b"\0"),
        b"LARATIVA M6 TEST".ljust(32, b"\0"),
        0, bytes(12),
    )
    struct.pack_into("<I", sb, 112, zlib.crc32(sb) & 0xFFFFFFFF)
    image[SB_OFFSET:SB_OFFSET + len(sb)] = sb

    root = inode_record(ROOT_DIRECTORY, ROOT_DIRECTORY, 0, 0, 0, DIR_FLAG, 0o755, "/")
    readme = inode_record(FILE_INODE, ROOT_DIRECTORY, len(welcome), DATA_START_BLOCK,
                          readme_blocks, FILE_FLAG, 0o444, "README.txt")
    inode_table_offset = INODE_TABLE_BLOCK * BLOCK
    image[inode_table_offset:inode_table_offset + 128] = root
    image[inode_table_offset + 128:inode_table_offset + 256] = readme
    data_offset = DATA_START_BLOCK * BLOCK
    image[data_offset:data_offset + len(welcome)] = welcome
    if elf_bytes is not None:
        bin_directory = inode_record(3, ROOT_DIRECTORY, 0, 0, 0, DIR_FLAG, 0o755, "BIN")
        elf_inode = inode_record(4, 3, len(elf_bytes), elf_start_block,
                                 elf_blocks, FILE_FLAG, 0o644, "ELFSMOKE.ELF")
        image[inode_table_offset + 256:inode_table_offset + 384] = bin_directory
        image[inode_table_offset + 384:inode_table_offset + 512] = elf_inode
        # Keep the preallocated ELF file zero-filled. Boot 1 writes the fixture;
        # boot 2 must recover it from the same disk image before executing it.

    output.parent.mkdir(parents=True, exist_ok=True)
    if output.is_symlink() or (output.exists() and not output.is_file()):
        raise ValueError("output must be a regular file path; block/character devices and symlinks are refused")
    output.write_bytes(image)
    print(f"Created disposable LARAFS v1 image: {output}")
    print(f"  size: {volume_bytes:,} bytes; blocks: {volume_blocks:,}; block size: {BLOCK}")
    print("  contents: /README.txt" + (" and zero-filled /BIN/ELFSMOKE.ELF (preallocated for two-boot persistence)" if elf_bytes is not None else "") + "; image is intended for isolated VM testing only")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path("build/LARAFS_TEST_IMAGE.img"))
    parser.add_argument("--size-mib", type=int, default=2)
    parser.add_argument("--elf-file", type=pathlib.Path, default=None, help="optional ELF fixture used only to reserve the exact file size; contents remain zero until boot 1")
    args = parser.parse_args()
    create_image(args.output, args.size_mib, args.elf_file)


if __name__ == "__main__":
    main()
