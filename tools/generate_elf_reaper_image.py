#!/usr/bin/env python3
"""Generate a quiet multi-page static PIC ELF64 reaper fixture.

Every spawned image verifies executable RX entry, initialized RW data, zeroed
BSS on both pages, BSS writability, and state preservation across a syscall
yield before exiting. Failure emits one explicit serial marker.
"""
from pathlib import Path
import argparse
import struct

ROOT = Path(__file__).resolve().parents[1]

BASE = 0x1000
DATA_FIRST_DWORD_VA = 0x3000
DATA_SECOND_DWORD_VA = 0x3004
BSS_FIRST_QWORD_VA = 0x3008
BSS_LAST_QWORD_VA = 0x4FF8
FAIL_VA = 0x1400
FAIL_MESSAGE = b"[ELF-REAPER-FAIL] RX/RW/BSS verification failed.\n"
BSS_SENTINEL = 0x13572468
code = bytearray()
labels: dict[str, int] = {}
rel32_fixups: list[tuple[int, str, int]] = []
rip_fixups: list[tuple[int, int, int]] = []


def emit(data: bytes) -> None:
    code.extend(data)


def mark(name: str) -> None:
    labels[name] = len(code)


def emit_rip_disp_placeholder() -> int:
    """Append and return a placeholder disp32; caller records instruction end."""
    patch_at = len(code)
    emit(b"\x00\x00\x00\x00")
    return patch_at


def emit_jne_fail() -> None:
    emit(b"\x0F\x85")
    patch_at = len(code)
    emit(b"\x00\x00\x00\x00")
    rel32_fixups.append((patch_at, "fail", BASE + len(code)))


def emit_cmp_dword_rip(target_va: int, expected: int) -> None:
    emit(b"\x81\x3D")
    patch_at = emit_rip_disp_placeholder()
    emit(struct.pack("<I", expected))
    rip_fixups.append((patch_at, target_va, BASE + len(code)))
    emit_jne_fail()


def emit_cmp_qword_zero_rip(target_va: int) -> None:
    emit(b"\x48\x83\x3D")
    patch_at = emit_rip_disp_placeholder()
    emit(b"\x00")
    rip_fixups.append((patch_at, target_va, BASE + len(code)))
    emit_jne_fail()


def emit_store_qword_imm32_rip(target_va: int, value: int) -> None:
    emit(b"\x48\xC7\x05")
    patch_at = emit_rip_disp_placeholder()
    emit(struct.pack("<I", value))
    rip_fixups.append((patch_at, target_va, BASE + len(code)))


# Confirm that the process entered its executable RX segment and can read the
# initialized bytes in its separate RW segment.
emit_cmp_dword_rip(DATA_FIRST_DWORD_VA, 0x4152414C)  # "LARA"
emit_cmp_dword_rip(DATA_SECOND_DWORD_VA, 0x50414552) # "REAP"

# Both first-page and last-page BSS qwords must be zero for every process.
emit_cmp_qword_zero_rip(BSS_FIRST_QWORD_VA)
emit_cmp_qword_zero_rip(BSS_LAST_QWORD_VA)

# Write and read back both ends of the two-page BSS range.
emit_store_qword_imm32_rip(BSS_FIRST_QWORD_VA, BSS_SENTINEL)
emit_store_qword_imm32_rip(BSS_LAST_QWORD_VA, BSS_SENTINEL)
emit_cmp_dword_rip(BSS_FIRST_QWORD_VA, BSS_SENTINEL)
emit_cmp_dword_rip(BSS_LAST_QWORD_VA, BSS_SENTINEL)

# Yield once so the kernel must save/restore this process's ring-3 context.
emit(b"\x48\xC7\xC0\x03\x00\x00\x00\xCD\x80")

# Verify that the process's RW/BSS state survived the syscall context switch.
emit_cmp_dword_rip(BSS_FIRST_QWORD_VA, BSS_SENTINEL)
emit_cmp_dword_rip(BSS_LAST_QWORD_VA, BSS_SENTINEL)

# Successful child exits quietly; the kernel's reaper loop counts its exit.
emit(b"\x48\xC7\xC0\x00\x00\x00\x00\xCD\x80\xEB\xFE")

# Failure path emits a single searchable marker, then exits.
mark("fail")
emit(b"\x48\xC7\xC0\x01\x00\x00\x00")            # SYS_WRITE
emit(b"\x48\x8D\x3D")                                  # lea rdi, [rip + disp32]
fail_lea_patch = len(code)
emit(b"\x00\x00\x00\x00")
emit(b"\x48\xC7\xC6" + struct.pack("<I", len(FAIL_MESSAGE))) # mov rsi, length
emit(b"\xCD\x80")                                         # int 0x80
emit(b"\x48\xC7\xC0\x00\x00\x00\x00\xCD\x80\xEB\xFE")

if BASE + len(code) > FAIL_VA or FAIL_VA + len(FAIL_MESSAGE) > BASE + 0x1000:
    raise SystemExit(f"reaper fixture code/message exceeds RX segment range: code={len(code)}")

# Resolve RIP-relative displacements after all instruction sizes are known.
for patch_at, target_va, next_rip in rip_fixups:
    code[patch_at:patch_at + 4] = struct.pack("<i", target_va - next_rip)
for patch_at, label, next_rip in rel32_fixups:
    code[patch_at:patch_at + 4] = struct.pack("<i", (BASE + labels[label]) - next_rip)
next_rip = BASE + fail_lea_patch + 4
code[fail_lea_patch:fail_lea_patch + 4] = struct.pack("<i", FAIL_VA - next_rip)

file_size = 0x2008
image = bytearray(file_size)
image[:16] = b"\x7fELF\x02\x01\x01\x00" + bytes(8)
struct.pack_into("<HHIQQQIHHHHHH", image, 16,
    3, 62, 1, BASE, 64, 0, 0, 64, 56, 2, 0, 0, 0)
# RX code segment: one page at vaddr 0x1000, file bytes at offset 0x1000.
rx_file_size = max(len(code), (FAIL_VA - BASE) + len(FAIL_MESSAGE))
if rx_file_size > 0x1000:
    raise SystemExit(f"RX fixture exceeds one page: {rx_file_size} bytes")
struct.pack_into("<IIQQQQQQ", image, 64,
    1, 5, 0x1000, 0x1000, 0x1000, rx_file_size, 0x1000, 0x1000)
# RW data segment: 8 initialized bytes plus two pages of zero-filled BSS.
struct.pack_into("<IIQQQQQQ", image, 120,
    1, 6, 0x2000, 0x3000, 0x3000, 8, 0x2000, 0x1000)
image[0x1000:0x1000 + len(code)] = code
image[FAIL_VA:FAIL_VA + len(FAIL_MESSAGE)] = FAIL_MESSAGE
image[0x2000:0x2008] = b"LARAREAP"

lines = ["#include <stdint.h>", '#include "elf_reaper_image.h"', "",
         "const uint8_t larativa_elf_reaper_image[] = {"]
for start in range(0, len(image), 16):
    lines.append("    " + ", ".join(f"0x{b:02X}u" for b in image[start:start + 16]) + ",")
lines += ["};", "const uint64_t larativa_elf_reaper_image_size = sizeof(larativa_elf_reaper_image);", ""]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument(
    "--output-dir", type=Path, default=ROOT / "build",
    help="directory for generated C/header fixtures (default: repository build/)",
)
args = parser.parse_args()
args.output_dir.mkdir(parents=True, exist_ok=True)
output_c = args.output_dir / "elf_reaper_image.c"
output_h = args.output_dir / "elf_reaper_image.h"

output_c.write_text("\n".join(lines), encoding="utf-8")
output_h.write_text(
    "#ifndef LARATIVA_ELF_REAPER_IMAGE_H\n"
    "#define LARATIVA_ELF_REAPER_IMAGE_H\n"
    "#include <stdint.h>\n"
    "extern const uint8_t larativa_elf_reaper_image[];\n"
    "extern const uint64_t larativa_elf_reaper_image_size;\n"
    "#endif\n",
    encoding="utf-8",
)
print(f"Generated {output_c} and {output_h} ({len(image)} bytes; code={len(code)} bytes; RX + RW/BSS=2 pages)")
