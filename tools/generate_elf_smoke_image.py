#!/usr/bin/env python3
"""Generate a tiny static PIC ELF64 ET_DYN fixture for the kernel ELF-loader QEMU smoke test."""
from pathlib import Path
import argparse
import struct

ROOT = Path(__file__).resolve().parents[1]

BASE = 0x1000
SUCCESS_VA = 0x1100
FAIL_VA = 0x1180
BSS_CHECK_VA = 0x3008
success = b"[USER] ELF64 loader PASS: RX/RW mappings and zeroed BSS verified.\n"
fail = b"[USER-FAIL] ELF64 loader BSS was not zero.\n"
code = bytearray()
labels: dict[str, int] = {}
fixups: list[tuple[int, str, int]] = []

def emit(data: bytes) -> None:
    code.extend(data)

def mark(name: str) -> None:
    labels[name] = len(code)

def emit_rel32(prefix: bytes, target: str) -> None:
    emit(prefix)
    fixups.append((len(code), target, len(code) + 4))
    emit(b"\x00\x00\x00\x00")

def emit_write(message_va: int, message: bytes) -> None:
    emit(b"\x48\xC7\xC0\x01\x00\x00\x00")  # mov rax, SYS_WRITE
    next_ip = BASE + len(code) + 7
    emit(b"\x48\x8D\x3D" + struct.pack("<i", message_va - next_ip))  # lea rdi, [rip+disp32]
    emit(b"\x48\xC7\xC6" + struct.pack("<I", len(message)))  # mov rsi, length
    emit(b"\xCD\x80")
    emit(b"\x48\xC7\xC0\x00\x00\x00\x00")  # mov rax, SYS_EXIT
    emit(b"\xCD\x80")
    emit(b"\xEB\xFE")  # remain in user mode if exit unexpectedly returns

# cmp qword ptr [rip + disp32], 0; jne fail. The checked address is the
# first BSS qword after the eight initialized bytes at vaddr 0x3000.
next_ip = BASE + len(code) + 8
emit(b"\x48\x83\x3D" + struct.pack("<i", BSS_CHECK_VA - next_ip) + b"\x00")
emit_rel32(b"\x0F\x85", "fail")
mark("success")
emit_write(SUCCESS_VA, success)
mark("fail")
emit_write(FAIL_VA, fail)

for patch_offset, target, next_offset in fixups:
    code[patch_offset:patch_offset + 4] = struct.pack("<i", labels[target] - next_offset)

if BASE + len(code) > SUCCESS_VA or SUCCESS_VA + len(success) > FAIL_VA or FAIL_VA + len(fail) > BASE + 0x200:
    raise SystemExit("smoke code/messages exceed the RX segment file range")

file_size = 0x2008
image = bytearray(file_size)
image[0:16] = b"\x7FELF\x02\x01\x01\x00" + bytes(8)
struct.pack_into("<HHIQQQIHHHHHH", image, 16,
    3, 62, 1, BASE, 64, 0, 0, 64, 56, 2, 0, 0, 0)
# RX code segment: one page at vaddr 0x1000, file bytes at offset 0x1000.
struct.pack_into("<IIQQQQQQ", image, 64, 1, 5, 0x1000, 0x1000, 0x1000, 0x200, 0x1000, 0x1000)
# RW data segment: one initialized qword plus two pages of zero-filled BSS.
struct.pack_into("<IIQQQQQQ", image, 120, 1, 6, 0x2000, 0x3000, 0x3000, 8, 0x2000, 0x1000)
image[0x1000:0x1000 + len(code)] = code
image[SUCCESS_VA:SUCCESS_VA + len(success)] = success
image[FAIL_VA:FAIL_VA + len(fail)] = fail
image[0x2000:0x2008] = b"LARAELF!"

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--binary-output", type=Path, default=ROOT / "build/ELF_SMOKE_IMAGE.ELF")
parser.add_argument(
    "--c-output", type=Path,
    help="optionally emit a C fixture source at this path (normally under build/)",
)
args = parser.parse_args()
args.binary_output.parent.mkdir(parents=True, exist_ok=True)
args.binary_output.write_bytes(image)

outputs = [str(args.binary_output)]
if args.c_output is not None:
    args.c_output.parent.mkdir(parents=True, exist_ok=True)
    lines = ["#include <stdint.h>", '#include "elf_smoke_image.h"', "",
             "const uint8_t larativa_elf_smoke_image[] = {"]
    for start in range(0, len(image), 16):
        chunk = image[start:start + 16]
        lines.append("    " + ", ".join(f"0x{b:02X}u" for b in chunk) + ",")
    lines += ["};", "const uint64_t larativa_elf_smoke_image_size = sizeof(larativa_elf_smoke_image);", ""]
    args.c_output.write_text("\n".join(lines), encoding="utf-8")
    outputs.append(str(args.c_output))
print(f"Generated {' and '.join(outputs)} ({len(image)} bytes, code={len(code)} bytes)")
