#!/usr/bin/env python3
"""Generate a quiet, multi-page static PIC ELF64 fixture that exits via syscall."""
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
OUTPUT_C = ROOT / "kernel/process/elf_reaper_image.c"
OUTPUT_H = ROOT / "kernel/process/elf_reaper_image.h"

BASE = 0x1000
# mov rax, SYS_EXIT(0); int 0x80; jmp $ (must never be reached)
code = bytes.fromhex("48 C7 C0 00 00 00 00 CD 80 EB FE")
file_size = 0x2008
image = bytearray(file_size)
image[:16] = b"\x7fELF\x02\x01\x01\x00" + bytes(8)
struct.pack_into("<HHIQQQIHHHHHH", image, 16,
    3, 62, 1, BASE, 64, 0, 0, 64, 56, 2, 0, 0, 0)
# RX code segment: one page, file-backed and executable.
struct.pack_into("<IIQQQQQQ", image, 64,
    1, 5, 0x1000, 0x1000, 0x1000, len(code), 0x1000, 0x1000)
# RW data segment: initialized bytes plus two-page memory extent for BSS/reclaim coverage.
struct.pack_into("<IIQQQQQQ", image, 120,
    1, 6, 0x2000, 0x3000, 0x3000, 8, 0x2000, 0x1000)
image[0x1000:0x1000 + len(code)] = code
image[0x2000:0x2008] = b"LARAREAP"

lines = ["#include <stdint.h>", '#include "elf_reaper_image.h"', "",
         "const uint8_t larativa_elf_reaper_image[] = {"]
for start in range(0, len(image), 16):
    lines.append("    " + ", ".join(f"0x{b:02X}u" for b in image[start:start + 16]) + ",")
lines += ["};", "const uint64_t larativa_elf_reaper_image_size = sizeof(larativa_elf_reaper_image);", ""]
OUTPUT_C.write_text("\n".join(lines), encoding="utf-8")
OUTPUT_H.write_text("#ifndef LARATIVA_ELF_REAPER_IMAGE_H\n#define LARATIVA_ELF_REAPER_IMAGE_H\n#include <stdint.h>\nextern const uint8_t larativa_elf_reaper_image[];\nextern const uint64_t larativa_elf_reaper_image_size;\n#endif\n", encoding="utf-8")
print(f"Generated {OUTPUT_C} ({len(image)} bytes; RX={len(code)} bytes; RW/BSS=2 pages)")
