#!/usr/bin/env python3
"""Host regression tests for the LaraFS two-boot disk snapshot verifier."""
from __future__ import annotations

import tempfile
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from verify_larafs_elf_disk import verify  # noqa: E402
from mk_larafs_image import create_image, BLOCK  # noqa: E402
from subprocess import run


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="larafs-disk-verifier-") as tmp:
        base = Path(tmp)
        fixture = base / "fixture.elf"
        image_tool = ROOT / "tools/generate_elf_smoke_image.py"
        run([sys.executable, str(image_tool), "--binary-output", str(fixture)], check=True, capture_output=True)
        before_path = base / "before.img"
        after_first_path = base / "after-first.img"
        after_second_path = base / "after-second.img"
        create_image(before_path, 2, fixture)

        before = bytearray(before_path.read_bytes())
        inode_offset = 2 * BLOCK + 3 * 128
        extent_start = int.from_bytes(before[inode_offset + 24:inode_offset + 32], "little")
        file_size = int.from_bytes(before[inode_offset + 16:inode_offset + 24], "little")
        data_offset = extent_start * BLOCK
        fixture_bytes = fixture.read_bytes()
        assert file_size == len(fixture_bytes)
        assert before[data_offset:data_offset + file_size] == bytes(file_size)

        first = bytearray(before)
        first[data_offset:data_offset + file_size] = fixture_bytes
        after_first_path.write_bytes(first)
        after_second_path.write_bytes(first)
        result = verify(before_path, after_first_path, after_second_path, fixture)
        assert result["boot1_changed_only_elf_extent"] == "true"
        assert result["boot2_disk_unchanged"] == "true"

        outside_mutation = bytearray(first)
        outside_mutation[BLOCK] ^= 1
        after_first_path.write_bytes(outside_mutation)
        try:
            verify(before_path, after_first_path, after_second_path, fixture)
        except ValueError as exc:
            assert "outside the ELF fixture extent" in str(exc)
        else:
            raise AssertionError("outside-extent mutation was accepted")

        after_first_path.write_bytes(first)
        changed_second = bytearray(first)
        changed_second[-1] ^= 1
        after_second_path.write_bytes(changed_second)
        try:
            verify(before_path, after_first_path, after_second_path, fixture)
        except ValueError as exc:
            assert "changed during/after boot 2" in str(exc)
        else:
            raise AssertionError("post-boot-2 disk mutation was accepted")

    print("PASS: LaraFS disk verifier accepts exact two-boot persistence and rejects out-of-extent/post-boot-2 writes")


if __name__ == "__main__":
    main()
