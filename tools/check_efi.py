#!/usr/bin/env python3
"""Minimal static validation for the LARATIVA x86-64 UEFI application."""
from pathlib import Path
import struct
import sys

path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / 'build' / 'BOOTX64.EFI'
data = path.read_bytes()

def u16(off): return struct.unpack_from('<H', data, off)[0]
def u32(off): return struct.unpack_from('<I', data, off)[0]

assert data[:2] == b'MZ', 'Missing DOS/PE signature'
pe = u32(0x3C)
assert data[pe:pe+4] == b'PE\0\0', 'Invalid PE signature'
coff = pe + 4
machine = u16(coff)
sections = u16(coff + 2)
opt_size = u16(coff + 16)
opt = coff + 20
magic = u16(opt)
entry = u32(opt + 16)
subsystem = u16(opt + 68)
assert machine == 0x8664, f'Expected AMD64, got 0x{machine:04x}'
assert magic == 0x20B, f'Expected PE32+, got 0x{magic:04x}'
assert subsystem == 10, f'Expected EFI application subsystem (10), got {subsystem}'
assert entry != 0, 'Missing entry point'
assert sections >= 1, 'No PE sections found'
# Optional-header data directory index 1 is Import Directory.
num_dirs_off = opt + (108 if magic == 0x20B else 92)
num_dirs = u32(num_dirs_off)
imports_rva = imports_size = 0
if num_dirs > 1:
    imports_rva, imports_size = struct.unpack_from('<II', data, num_dirs_off + 4 + 8)
assert imports_rva == 0 and imports_size == 0, 'Unexpected external imports in freestanding EFI image'
print(f'PASS: {path}')
print(f'  machine=AMD64  format=PE32+  subsystem=EFI application')
print(f'  entry_rva=0x{entry:x}  sections={sections}  external_imports=none')
print('NOTE: Static validation only; firmware/VM execution has not been performed here.')
