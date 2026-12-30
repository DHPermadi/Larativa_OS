#!/usr/bin/env python3
"""M9 source contracts for APIC-driven PS/2 input and event-blocked desktop."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
read = lambda name: (root / name).read_text()
ps2 = read("kernel/gui/ps2.c")
input_c = read("kernel/gui/input.c")
input_h = read("kernel/gui/input.h")
ioapic_h = read("kernel/arch/x86_64/ioapic.h")
interrupts = read("kernel/arch/x86_64/interrupts.c")
sched = read("kernel/sched/scheduler.c")
sched_h = read("kernel/sched/scheduler.h")
desktop = read("kernel/gui/desktop.c")
kernel = read("kernel/kernel.c")
checks = {
    "ISA IRQ1 and IRQ12 have reserved APIC vectors": "LARATIVA_IOAPIC_VECTOR_KEYBOARD 0x51u" in ioapic_h and "LARATIVA_IOAPIC_VECTOR_MOUSE    0x5Cu" in ioapic_h,
    "PS/2 controller enables device IRQs only after routes succeed": "keyboard_irq = larativa_ioapic_route_isa_irq(1u" in ps2 and "mouse_irq = larativa_ioapic_route_isa_irq(12u" in ps2 and "irq_config |= 0x01u" in ps2 and "irq_config |= 0x02u" in ps2,
    "PS/2 IRQ drain is bounded": "PS2_IRQ_DRAIN_LIMIT 16u" in ps2 and "larativa_ps2_handle_irq" in input_h,
    "IRQ dispatch drains device bytes then sends LAPIC EOI": "larativa_ps2_handle_irq((uint8_t)frame->vector)" in interrupts and "larativa_lapic_eoi();" in interrupts,
    "Input queue uses a bounded SPSC head/tail protocol": "tail - head" in input_c and "g_event_tail = tail + 1u" in input_c and "g_event_head = head + 1u" in input_c,
    "Polling fallback does not consume IRQ-owned device bytes": "g_mouse_irq_enabled) || (!aux && g_keyboard_irq_enabled" in ps2,
    "Desktop task blocks only after checking queue with interrupts disabled": "larativa_cli();" in desktop and "larativa_input_has_pending_events()" in desktop and "larativa_scheduler_block_current()" in desktop,
    "desktop does not block when any detected PS/2 device is polling-only": "larativa_ps2_can_block_desktop()" in desktop and "larativa_sti();" in desktop and "larativa_hlt();" in desktop,
    "PS/2 block policy requires all detected devices to be IRQ routed": "(!g_keyboard_present || g_keyboard_irq_enabled)" in ps2 and "(!g_mouse_present || g_mouse_irq_enabled)" in ps2,
    "PS/2 init holds CPU interrupts while enabling routes and drains pending output": "saved_irq_flags = larativa_irq_save()" in ps2 and "if (keyboard_irq || mouse_irq) flush_output();" in ps2 and "larativa_irq_restore(saved_irq_flags)" in ps2,
    "Scheduler supports blocked and woken tasks": "TASK_BLOCKED" in sched and "larativa_scheduler_wake_task" in sched and "larativa_scheduler_block_current" in sched_h,
    "Input IRQ wakes desktop task": "larativa_scheduler_wake_task(larativa_desktop_task_id())" in ps2,
    "Desktop task ID is bound after scheduler task creation": "larativa_desktop_set_task_id(desktop_task)" in kernel,
}
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "M9 source contract failed"
print("NOTE: Source contract only. Actual IRQ routing/wakeup requires QEMU or physical runtime test.")
