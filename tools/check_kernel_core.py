#!/usr/bin/env python3
"""Static source checks for LARATIVA Kernel Core M2 (not a runtime test)."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
asm = (root / "kernel/arch/x86_64/interrupt_stubs.S").read_text()
header = (root / "kernel/include/larativa_kernel.h").read_text()

vectors = {int(v) for v in re.findall(r"^larativa_isr_(\d+):$", asm, re.M)}
expected = set(range(256))
assert vectors == expected, f"ISR stubs mismatch: missing={sorted(expected-vectors)}, extra={sorted(vectors-expected)}"

error_vectors = {8, 10, 11, 12, 13, 14, 17, 21, 29, 30}
for vector in range(256):
    match = re.search(rf"^larativa_isr_{vector}:\n(.*?)(?=^larativa_isr_\d+:|^\.section )", asm, re.M | re.S)
    assert match, f"Missing body for vector {vector}"
    body = match.group(1)
    if vector in error_vectors:
        assert "pushq $0" not in body, f"Vector {vector} already receives a CPU error code"
    else:
        assert "pushq $0" in body, f"Vector {vector} needs a synthetic error code"
    assert f"pushq ${vector}" in body, f"Vector {vector} does not push its vector number"

for required in (
    "andq $-16, %rsp",
    "subq $32, %rsp",
    "callq larativa_interrupt_dispatch",
    "movq %rax, %rsp",
    "iretq",
):
    assert required in asm, f"Missing common ISR operation: {required}"

for required in (
    "offsetof(larativa_interrupt_frame_t, vector) == 120",
    "offsetof(larativa_interrupt_frame_t, error_code) == 128",
    "offsetof(larativa_interrupt_frame_t, rip) == 136",
    "offsetof(larativa_interrupt_frame_t, rflags) == 152",
    "offsetof(larativa_interrupt_frame_t, rsp) == 160",
    "offsetof(larativa_interrupt_frame_t, ss) == 168",
    "sizeof(larativa_interrupt_frame_t) == 176",
):
    assert required in header, f"Missing interrupt-frame layout assertion: {required}"

print("PASS: exactly 256 ISR stubs exist")
print("PASS: CPU-error-code and synthetic-error-code vectors are normalized")
print("PASS: common ISR has stack alignment, Microsoft x64 shadow space, C dispatch, and IRETQ")
print("PASS: C interrupt-frame offsets match the complete 176-byte long-mode frame")
print("PASS: ISR dispatcher can return a different task frame before IRETQ")
print("NOTE: Source/static checks only; no CPU/firmware runtime execution was performed.")
