#!/usr/bin/env python3
"""Verify that the LaraFS ELF fixture was persisted exactly across two VM boots."""
from __future__ import annotations

import argparse
import hashlib
import struct
from pathlib import Path

BLOCK_SIZE = 4096
INODE_TABLE_BLOCK = 2
ELF_INODE_INDEX = 3  # root, README.txt, BIN, ELFSMOKE.ELF
EXPECTED_INODE = 4
EXPECTED_NAME = b"ELFSMOKE.ELF"


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_elf_extent(image: bytes) -> tuple[int, int]:
    inode_offset = INODE_TABLE_BLOCK * BLOCK_SIZE + ELF_INODE_INDEX * 128
    if len(image) < inode_offset + 128:
        raise ValueError("disk image is too short to contain the expected ELF inode")
    inode, _parent, file_size, extent_start, extent_blocks, flags, _mode = struct.unpack_from(
        "<QQQQQII", image, inode_offset
    )
    name = image[inode_offset + 48:inode_offset + 112].split(b"\0", 1)[0]
    if inode != EXPECTED_INODE or name != EXPECTED_NAME or not (flags & 2):
        raise ValueError("disk image does not contain the expected /BIN/ELFSMOKE.ELF inode")
    if file_size <= 0 or extent_start <= 0 or extent_blocks <= 0:
        raise ValueError("ELF inode has an empty or invalid extent")
    start = extent_start * BLOCK_SIZE
    end = start + extent_blocks * BLOCK_SIZE
    if end > len(image) or file_size > end - start:
        raise ValueError("ELF inode extent is outside the disk image or too small")
    return start, file_size


def verify(before_path: Path, after_first_path: Path, after_second_path: Path,
           fixture_path: Path, manifest_path: Path | None = None) -> dict[str, str]:
    before = before_path.read_bytes()
    after_first = after_first_path.read_bytes()
    after_second = after_second_path.read_bytes()
    fixture = fixture_path.read_bytes()

    if not fixture:
        raise ValueError("ELF fixture is empty")
    if len(before) != len(after_first) or len(before) != len(after_second):
        raise ValueError("disk image size changed between snapshots")

    start, file_size = read_elf_extent(before)
    end = start + file_size
    if file_size != len(fixture):
        raise ValueError(f"ELF inode size ({file_size}) does not match fixture ({len(fixture)})")
    if before[start:end] != bytes(file_size):
        raise ValueError("ELF fixture extent was not zero-filled before boot 1")
    if after_first[start:end] != fixture:
        raise ValueError("boot 1 did not persist the complete ELF fixture at its LaraFS extent")

    outside_delta = [
        i for i, (old, new) in enumerate(zip(before, after_first))
        if (old != new and not (start <= i < end))
    ]
    if outside_delta:
        preview = ", ".join(str(i) for i in outside_delta[:8])
        raise ValueError(f"boot 1 modified bytes outside the ELF fixture extent (first offsets: {preview})")

    if after_second != after_first:
        changed = next(i for i, (a, b) in enumerate(zip(after_first, after_second)) if a != b)
        raise ValueError(f"disk image changed during/after boot 2 (first differing offset: {changed})")

    values = {
        "disk_sha256_before_boot1": sha256(before),
        "disk_sha256_after_boot1_before_boot2": sha256(after_first),
        "disk_sha256_after_boot2": sha256(after_second),
        "fixture_sha256": sha256(fixture),
        "elf_extent_offset": str(start),
        "elf_file_size": str(file_size),
        "boot1_changed_only_elf_extent": "true",
        "boot2_disk_unchanged": "true",
    }
    if values["disk_sha256_before_boot1"] == values["disk_sha256_after_boot1_before_boot2"]:
        raise ValueError("disk hash did not change after boot 1; persistence write is not evidenced")
    if values["disk_sha256_after_boot1_before_boot2"] != values["disk_sha256_after_boot2"]:
        raise ValueError("disk SHA-256 differs between the post-boot-1 and post-boot-2 snapshots")

    if manifest_path is not None:
        manifest_path.parent.mkdir(parents=True, exist_ok=True)
        manifest_path.write_text("".join(f"{key}={value}\n" for key, value in values.items()), encoding="utf-8")
    return values


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before-boot1", type=Path, required=True)
    parser.add_argument("--after-boot1", type=Path, required=True)
    parser.add_argument("--after-boot2", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, required=True)
    parser.add_argument("--manifest", type=Path)
    args = parser.parse_args()
    values = verify(args.before_boot1, args.after_boot1, args.after_boot2, args.fixture, args.manifest)
    print("PASS: pre-boot-1 ELF extent was zero-filled")
    print("PASS: boot 1 persisted the exact ELF fixture; all disk changes stayed inside its extent")
    print("PASS: boot 2 left the disk byte-identical to the post-boot-1 snapshot")
    for key, value in values.items():
        print(f"{key}={value}")


if __name__ == "__main__":
    main()
