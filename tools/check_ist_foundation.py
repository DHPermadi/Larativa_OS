#!/usr/bin/env python3
"""Strict static checks for Prototype 0.10.9 guarded exception IST foundation."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
read = lambda p: (root / p).read_text()
gdt = read("kernel/arch/x86_64/gdt.c")
idt = read("kernel/arch/x86_64/idt.c")
ist = read("kernel/arch/x86_64/ist.c")
kernel = read("kernel/kernel.c")
interrupts = read("kernel/arch/x86_64/interrupts.c")
stubs = read("kernel/arch/x86_64/interrupt_stubs.S")
guarded = read("kernel/mm/guarded_stack.c")
memory = read("kernel/mm/memory.h")

for field in ("g_tss.rsp1 = 0;", "g_tss.rsp2 = 0;", "g_tss.ist5 = 0;",
              "g_tss.ist6 = 0;", "g_tss.ist7 = 0;"):
    assert field in gdt, "explicit reserved TSS initialization missing: " + field
configure = gdt[gdt.index("bool larativa_gdt_configure_exception_ists"):].split("\n}\n", 1)[0]
assert "g_tss.ist1 = double_fault_top" in configure
assert "g_tss.ist4 = page_fault_top" in configure
assert "g_tss.ist2" not in configure and "g_tss.ist3" not in configure
assert "g_tss.rsp0" not in configure
assert "set_gate(14, (uintptr_t)larativa_isr_stub_table[14], 4)" in idt
assert "set_gate(8, (uintptr_t)larativa_isr_stub_table[8], 1)" in idt
assert "set_gate((uint8_t)vector, (uintptr_t)larativa_isr_stub_table[vector], 0)" in idt
assert "larativa_idt_ist_index(13) != 0u" in ist
assert 'LARATIVA_IST_DF_TAG "ist-double-fault"' in ist
assert 'LARATIVA_IST_PF_TAG "ist-page-fault"' in ist
assert "LARATIVA_IST_STACK_PAGES 4u" in ist
assert "true, &g_double_fault_ist" in ist and "true, &g_page_fault_ist" in ist
assert "larativa_guarded_stack_verify" in ist
assert ist.index("larativa_gdt_configure_exception_ists") < ist.index("larativa_idt_enable_exception_ists")
assert kernel.index("larativa_vmm_init()") < kernel.index("larativa_ist_foundation_init()") < kernel.index("larativa_scheduler_start()")
assert "larativa_ist_foundation_test()" in kernel
assert "larativa_ist_foundation_try_recover(frame, handler_rsp" in interrupts
assert "leaq -8(%rsp), %rdx" in stubs
assert "callq larativa_interrupt_dispatch" in stubs
assert "larativa_guarded_stack_create_tagged" in memory
assert "larativa_guarded_stack_create_owned" in guarded and "allocation_tag" in guarded and "persistent" in guarded
assert "translated != stack->physical_base + page * LARATIVA_PAGE_SIZE" in guarded
print("PASS: IST4 PF / IST1 DF, tagged persistent 4-page guard stacks, activation ordering and handler-RSP contracts")
