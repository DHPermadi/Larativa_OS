#!/usr/bin/env python3
"""Static contract checks for the M8.4 x86-64 interrupt/task context layout.

This verifies source/assembly contracts and ABI arithmetic. It is not a CPU or
firmware runtime test; use run_m8_4_qemu.sh for that.
"""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
HEADER = (ROOT / "kernel/include/larativa_kernel.h").read_text()
ASM = (ROOT / "kernel/arch/x86_64/interrupt_stubs.S").read_text()
SCHED = (ROOT / "kernel/sched/scheduler.c").read_text()
INTERRUPTS = (ROOT / "kernel/arch/x86_64/interrupts.c").read_text()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)
    print(f"PASS: {message}")


# The C structure is the reverse of the pushes performed by the common ISR.
fields = [
    "r15", "r14", "r13", "r12", "r11", "r10", "r9", "r8",
    "rdi", "rsi", "rbp", "rbx", "rdx", "rcx", "rax",
    "vector", "error_code", "rip", "cs", "rflags", "rsp", "ss",
]
for index, field in enumerate(fields):
    expected = index * 8
    pattern = rf"offsetof\(larativa_interrupt_frame_t,\s*{field}\)\s*==\s*{expected}"
    require(re.search(pattern, HEADER) is not None,
            f"interrupt frame {field} offset = {expected}")
require("offsetof(larativa_interrupt_frame_t, rsp) == 160" in HEADER and
        "offsetof(larativa_interrupt_frame_t, ss) == 168" in HEADER and
        "sizeof(larativa_interrupt_frame_t) == 176" in HEADER,
        "long-mode IRETQ frame includes RSP/SS and totals 176 bytes")
require("sizeof(larativa_interrupt_frame_t) == 160" not in HEADER,
        "rejects obsolete/incomplete 160-byte frame contract")

pushes = re.findall(r"^\s*pushq\s+%([a-z0-9]+)\s*$", ASM, flags=re.M)
expected_pushes = ["rax", "rcx", "rdx", "rbx", "rbp", "rsi", "rdi",
                   "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"]
require(pushes[:15] == expected_pushes,
        "ISR saves all 15 general-purpose registers in the declared order")
require("movq %rbx, %rcx" in ASM and "andq $-16, %rsp" in ASM and
        "subq $32, %rsp" in ASM and "callq larativa_interrupt_dispatch" in ASM,
        "ISR passes frame using Microsoft x64 ABI alignment and 32-byte shadow space")
require("movq %rax, %rsp" in ASM and "addq $16, %rsp" in ASM and "iretq" in ASM,
        "ISR restores the selected frame and returns through IRETQ")

# Validate the synthetic initial stack-frame arithmetic for a representative
# 16-byte-aligned stack top. The values are independent of the chosen address.
frame_bytes = 176
synthetic_return_and_shadow = 40
stack_top = 0xFFFF900000100000
resume_rsp = stack_top - synthetic_return_and_shadow
frame_address = resume_rsp - frame_bytes
require(stack_top % 16 == 0 and resume_rsp % 16 == 8,
        "initial task entry RSP satisfies Microsoft x64 entry alignment")
require(frame_address % 8 == 0 and frame_address + frame_bytes == resume_rsp,
        "synthetic IRETQ frame is 8-byte aligned and ends at resume RSP")
require(resume_rsp + synthetic_return_and_shadow == stack_top,
        "synthetic return address plus 32-byte shadow area fits exactly")
require("frame->rcx = task_id" in SCHED and
        "frame->rip = (uint64_t)(uintptr_t)larativa_task_trampoline" in SCHED and
        "frame->cs = LARATIVA_TASK_CODE_SELECTOR" in SCHED and
        "frame->rflags = LARATIVA_TASK_RFLAGS" in SCHED and
        "frame->rsp = final_rsp" in SCHED and
        "frame->ss = LARATIVA_TASK_DATA_SELECTOR" in SCHED,
        "initial frame seeds task argument, trampoline RIP, kernel CS, RFLAGS, saved RSP and SS")

require("frame->cs != LARATIVA_TASK_CODE_SELECTOR" in SCHED and
        "frame->ss != LARATIVA_TASK_DATA_SELECTOR" in SCHED and
        "!is_canonical_address(frame->rsp)" in SCHED and
        "frame->rsp < task->stack.stack_base" in SCHED and
        "frame->rsp > task->stack.stack_top - LARATIVA_TASK_STACK_RESERVE" in SCHED and
        "LARATIVA_RFLAGS_IOPL_MASK" in SCHED and
        "LARATIVA_RFLAGS_NT" in SCHED and "LARATIVA_RFLAGS_VM" in SCHED and
        "is_canonical_address(frame->rip)" in SCHED,
        "resume validation rejects wrong selector, unsafe flags and non-canonical RIP")
user_frame_branch = SCHED[SCHED.index("if (task->user_mode)"):SCHED.index("    } else {", SCHED.index("if (task->user_mode)"))]
kernel_frame_branch = SCHED[SCHED.index("    } else {", SCHED.index("if (task->user_mode)")):SCHED.index("    }\n    return true;", SCHED.index("if (task->user_mode)"))]
require("frame_address < task->stack.stack_base" in SCHED and
        "frame_end > task->stack.stack_top" in user_frame_branch and
        "frame_end > task->stack.stack_top - LARATIVA_TASK_STACK_RESERVE" in kernel_frame_branch and
        "Check bounds before dereferencing" in SCHED,
        "resume validation bounds-checks full CPL3 frame through stack_top and kernel frame reserve")
require("frame->cs != 0x23ULL" in user_frame_branch and "frame->ss != 0x1BULL" in user_frame_branch and
        all(token not in user_frame_branch for token in ("frame->rip", "frame->rsp", "frame->rflags")),
        "user frame validates kernel-owned CS/SS only; user RIP/RSP/RFLAGS remain user fault state")
require("!task_frame_is_within_stack(task, task->saved_frame)" in SCHED,
        "new task frame is validated before it is registered runnable")
create_failure_start = SCHED.index("if (!task->saved_frame || !task_frame_is_within_stack(task, task->saved_frame))")
create_failure_end = SCHED.index("    task->id = id;", create_failure_start)
create_failure_block = SCHED[create_failure_start:create_failure_end]
require("trace_task_context(task)" not in create_failure_block and
        "frame_ptr=" in create_failure_block and "stack_base=" in create_failure_block,
        "rejected initial frame is diagnosed without dereferencing untrusted frame fields")

require("larativa_scheduler_on_timer(frame)" in INTERRUPTS and
        "larativa_lapic_eoi()" in INTERRUPTS and
        "larativa_scheduler_yield_from_interrupt(frame)" in INTERRUPTS,
        "APIC timer and cooperative yield both enter the frame-return scheduler path")
require("stats.worker_a_iterations != 0" in SCHED and
        "stats.worker_b_iterations != 0" in SCHED and
        "stats.ipc_self_test_passed" in SCHED and
        "[PASS] M8.4 runtime self-test: >=8192 context switches" in SCHED and
        "stats.context_switches >= LARATIVA_M8_4_MIN_CONTEXT_SWITCHES" in SCHED,
        "runtime PASS marker requires both workers to execute and IPC payload verification")
require("message.sender == 1u" in SCHED and
        "message.type == LARATIVA_IPC_TEST_TYPE" in SCHED and
        "message.value == LARATIVA_IPC_TEST_VALUE" in SCHED,
        "IPC proof checks exact sender, message type and payload")

print("NOTE: Static contract checks only; QEMU/OVMF is required to prove CPU context switches.")
