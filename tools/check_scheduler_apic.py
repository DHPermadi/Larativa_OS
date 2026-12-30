#!/usr/bin/env python3
"""Static/source validation for LARATIVA M4 APIC, scheduler and IPC."""
from pathlib import Path
import struct

root = Path(__file__).resolve().parents[1]
apic = (root / "kernel/arch/x86_64/apic.c").read_text()
sched = (root / "kernel/sched/scheduler.c").read_text()
sched_h = (root / "kernel/sched/scheduler.h").read_text()
interrupts = (root / "kernel/arch/x86_64/interrupts.c").read_text()
asm = (root / "kernel/arch/x86_64/interrupt_stubs.S").read_text()
gdt = (root / "kernel/arch/x86_64/gdt.c").read_text()
kernel = (root / "kernel/kernel.c").read_text()

checks = {
    "IA32_APIC_BASE MSR number": "IA32_APIC_BASE_MSR       0x1Bu" in apic,
    "xAPIC and x2APIC modes recognized": "IA32_APIC_BASE_X2_ENABLE" in apic and "g_x2apic_mode" in apic and "CPUID_ECX_X2APIC" in apic,
    "xAPIC MMIO mapped with cache-disable flags": "LARATIVA_VM_PWT | LARATIVA_VM_PCD" in apic,
    "APIC global enable": "IA32_APIC_BASE_ENABLE" in apic,
    "APIC spurious vector enabled": "APIC_SVR_ENABLE | 0xFFu" in apic,
    "local APIC EOI implemented": "APIC_REG_EOI" in apic and "void larativa_lapic_eoi" in apic,
    "APIC periodic timer configured": "APIC_LVT_PERIODIC" in apic and "LARATIVA_LAPIC_TIMER_VECTOR" in apic,
    "PIT channel 2 calibration path": "PIT_CHANNEL2_MODE0" in apic and "PIT_10MS_COUNT" in apic and "calibrate_timer_10ms" in apic,
    "calibrated 10 ms count maps to 100 Hz": "periodic_count = count_10ms" in apic and "g_ticks_per_second = 100" in apic,
    "timer calibration fallback documented in code": "TIMER_FALLBACK_COUNT" in apic and "uncalibrated fallback count" in apic,
    "context switch frame returned by ISR dispatcher": "return next->saved_frame" in sched and "movq %rax, %rsp" in asm,
    "new task frame has ABI shadow space, alignment and explicit IRETQ RSP/SS": "stack_top - 40ULL" in sched and "32-byte Microsoft" in sched and "caller shadow area" in sched and "frame->rsp = final_rsp" in sched and "frame->ss = LARATIVA_TASK_DATA_SELECTOR" in sched,
    "task resume frame validated against guarded stack": "task_frame_is_within_stack" in sched and "Refusing invalid task resume frame" in sched,
    "task context trace reports frame, saved RSP and SS": "resume_rsp=" in sched and "resume_ss=" in sched and "saved_frame=" in sched and "entry=" in sched,
    "new task starts with interrupts disabled until safe point": "LARATIVA_TASK_RFLAGS 0x002ULL" in sched,
    "task stacks use M3 two-sided guard allocator": "larativa_guarded_stack_create" in sched and "larativa_guarded_stack_verify" in sched,
    "round-robin task selection": "(g_current_task + step) % g_task_count" in sched,
    "runtime self-test gates on at least 8192 context switches": "LARATIVA_M8_4_MIN_CONTEXT_SWITCHES 8192ULL" in sched and "stats.context_switches >= LARATIVA_M8_4_MIN_CONTEXT_SWITCHES" in sched,
    "timer tick increments scheduler clock": "++g_ticks" in sched,
    "cooperative yield vector routed": "frame->vector == 0x81u" in interrupts,
    "APIC timer vector routed and EOIed": "frame->vector == LARATIVA_LAPIC_TIMER_VECTOR" in interrupts and "larativa_lapic_eoi" in interrupts,
    "TSS RSP0 can be updated from the selected context's saved RSP": "larativa_gdt_set_rsp0" in gdt and "larativa_gdt_set_rsp0(next->saved_frame->rsp)" in sched and "larativa_gdt_set_rsp0(next->stack.stack_top)" in sched,
    "bounded per-task IPC mailboxes": "LARATIVA_MAILBOX_CAPACITY 8u" in sched and "larativa_ipc_send" in sched and "larativa_ipc_receive" in sched,
    "kernel starts APIC and scheduler after M3": "larativa_lapic_init" in kernel and "larativa_scheduler_prepare_demo_tasks" in kernel and "larativa_scheduler_start" in kernel,
    "M4 remains ring-0/single-core": "kernel ring 0 only" in sched and "single-core and ring-0 only" in kernel,
}
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "One or more M4 source checks failed"

binary = root / "build/BOOTX64.EFI"
assert binary.exists(), "EFI output missing"
data = binary.read_bytes()
pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe+4] == b"PE\0\0"
coff = pe + 4
machine = struct.unpack_from("<H", data, coff)[0]
opt_size = struct.unpack_from("<H", data, coff + 16)[0]
opt = coff + 20
magic = struct.unpack_from("<H", data, opt)[0]
assert machine == 0x8664 and magic == 0x20B
num_dirs = struct.unpack_from("<I", data, opt + 108)[0]
if num_dirs > 1:
    import_rva, import_size = struct.unpack_from("<II", data, opt + 108 + 4 + 8)
    assert import_rva == 0 and import_size == 0, "Unexpected external import table"
print(f"PASS: EFI image is AMD64 PE32+ with no external import directory ({len(data):,} bytes)")
print("NOTE: Static validation only; APIC timing, task switches and IPC need a UEFI VM or physical PC.")
