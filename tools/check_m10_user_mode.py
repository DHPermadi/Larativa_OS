#!/usr/bin/env python3
"""Static contract checks for the first protected ring-3 process path."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
read = lambda p: (root / p).read_text()
sched = read("kernel/sched/scheduler.c")
vmm = read("kernel/mm/vmm.c")
memh = read("kernel/mm/memory.h")
idt = read("kernel/arch/x86_64/idt.c")
irq = read("kernel/arch/x86_64/interrupts.c")
syscall = read("kernel/syscall/syscall.c")
proc = read("kernel/process/process.c")
asm = read("kernel/process/user_demo.S")
gdt = read("kernel/arch/x86_64/gdt.c")
user_layout = read("kernel/mm/user_layout.h")
checks = {
    "kernel CR3 captured before task records receive address space": sched.index("g_kernel_address_space = larativa_vmm_current_root()") < sched.index("g_task_records[i].address_space_root = g_kernel_address_space"),
    "user code/data selectors and CPL3 initial frame": all(x in sched for x in ("frame->cs = 0x23ULL", "frame->ss = 0x1BULL", "frame->rflags = 0x202ULL")),
    "user stack follows Microsoft x64 entry alignment": "(user_stack_top & 0xFULL) != 8ULL" in sched and "user_stack_top - 8u" in proc,
    "ring-3 syscall vector has DPL3": "g_idt[0x80u].type_attributes = 0xEEu" in idt,
    "per-process root copies inherited mappings supervisor-only and leaves its private slot empty": "destination[i] = source[i] & ~PAGE_USER" in vmm and "destination[i] = 0" in vmm and "audit_inherited_user_mappings(source" in vmm,
    "user PML4 slot is dynamically selected from actual free lower-half entries": all(x in user_layout for x in ("LARATIVA_USER_PML4_FIRST_SLOT 1u", "LARATIVA_USER_PML4_LAST_SLOT 255u", "pml4[slot] & LARATIVA_PML4_PAGE_PRESENT")) and "larativa_vmm_select_user_pml4_slot(source, &g_user_pml4_slot)" in vmm,
    "diagnostic PML4 slot 128 is reserved": "LARATIVA_DIAGNOSTICS_PML4_SLOT 128u" in user_layout and "slot == LARATIVA_DIAGNOSTICS_PML4_SLOT" in user_layout,
    "selected user PML4 slot is reserved against later kernel mapping": "g_current_root != g_kernel_root" in vmm and "REJECT_RESERVED_USER_SLOT" in vmm,
    "user code and stack addresses derive from selected slot": all(x in proc for x in ("larativa_vmm_user_region_base()", "user_region + USER_CODE_OFFSET", "user_region + USER_STACK_OFFSET")) and "USER_CODE_BASE" not in proc,
    "separate user address spaces and user page mappings": all(x in proc for x in ("larativa_vmm_space_create", "LARATIVA_VM_USER | LARATIVA_VM_EXEC", "LARATIVA_VM_USER | LARATIVA_VM_WRITE")),
    "user ranges enforce USER/WRITE/EXEC permissions": all(x in vmm for x in ("PAGE_USER", "PAGE_WRITE", "PAGE_NX")) and "larativa_vmm_space_user_range" in memh,
    "scheduler switches CR3 and updates TSS RSP0": "larativa_vmm_activate_root(next->address_space_root)" in sched and "larativa_gdt_set_rsp0(next->stack.stack_top)" in sched,
    "syscall ABI provides exit/write/getpid/yield": all(x in syscall for x in ("LARATIVA_SYS_EXIT", "LARATIVA_SYS_WRITE", "LARATIVA_SYS_GETPID", "LARATIVA_SYS_YIELD")),
    "syscall write validates user pointer before copying": syscall.index("larativa_vmm_space_user_range") < syscall.index("write_user_bytes(frame->rdi"),
    "user exceptions terminate only offending task": "(frame->cs & 3u) == 3u" in irq and "larativa_scheduler_exit_current_from_interrupt(frame)" in irq,
    "user demo enters kernel only through INT 0x80": "int $0x80" in asm,
    "two separate ring-3 demo processes created": 'larativa_process_spawn_demo_task("user-demo-a")' in proc and 'larativa_process_spawn_demo_task("user-demo-b")' in proc,
    "ring-3 demo fails closed without CPU NX": "if (!larativa_vmm_nx_available())" in proc and "Ring-3 demo disabled" in proc,
    "ring-3 resume permits interrupt frame to end at kernel stack_top": "frame_end > task->stack.stack_top" in sched,
    "ring-3 resume does not reject user RIP/RSP/RFLAGS before CPL3 return": "Do not validate user RIP/RSP/RFLAGS here" in sched,
    "ring-3 regression variants cover yield, loop and zero user RSP": all(x in asm for x in ("LARATIVA_USER_DEMO_VARIANT == 1", "LARATIVA_USER_DEMO_VARIANT == 2", "LARATIVA_USER_DEMO_VARIANT == 3", "xorq %rsp, %rsp")),
    "scheduler emits one bounded ring-3 timer-preemption acceptance marker": all(x in sched for x in ("g_user_context_switches >= 1024u", "g_user_preemption_marker_reported", "M10 ring-3 timer preemption reached 1024")),
    "GDT defines user code and data descriptors": "0x00AFFA000000FFFFULL" in gdt and "0x00CFF2000000FFFFULL" in gdt,
}
for name, ok in checks.items(): print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "M10 user-mode static contract failed"
print("NOTE: Static checks only. Ring-3 syscall, isolation, fault recovery and context-switch behaviour require QEMU/OVMF or hardware runtime tests.")
