#include "larativa_kernel.h"
#include "cpu.h"
#include "../../mm/memory.h"
#include "apic.h"
#include "../../sched/scheduler.h"
#include "../../gui/input.h"
#include "ioapic.h"
#include "../../syscall/syscall.h"
#include "ist.h"
#include "../../mm/actual_stack_overflow_fault.h"
#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_TEST
#include "../../mm/actual_stack_overflow_test.h"
#endif

#define PIC1_COMMAND 0x20u
#define PIC1_DATA    0x21u
#define PIC2_COMMAND 0xA0u
#define PIC2_DATA    0xA1u
#define PIC_EOI      0x20u
#define PIC1_OFFSET  0x20u
#define PIC2_OFFSET  0x28u

static LARATIVA_NORETURN void fatal_halt(void) {
    larativa_cli();
    for (;;) larativa_hlt();
}

void larativa_pic_init_masked(void) {
    /* Remap legacy 8259 IRQs away from CPU exception vectors, then mask all. */
    larativa_out8(PIC1_COMMAND, 0x11);
    larativa_io_wait();
    larativa_out8(PIC2_COMMAND, 0x11);
    larativa_io_wait();
    larativa_out8(PIC1_DATA, PIC1_OFFSET);
    larativa_io_wait();
    larativa_out8(PIC2_DATA, PIC2_OFFSET);
    larativa_io_wait();
    larativa_out8(PIC1_DATA, 0x04);
    larativa_io_wait();
    larativa_out8(PIC2_DATA, 0x02);
    larativa_io_wait();
    larativa_out8(PIC1_DATA, 0x01);
    larativa_io_wait();
    larativa_out8(PIC2_DATA, 0x01);
    larativa_io_wait();
    larativa_out8(PIC1_DATA, 0xFF);
    larativa_out8(PIC2_DATA, 0xFF);
}

static void pic_send_eoi(uint64_t vector) {
    if (vector >= PIC2_OFFSET) larativa_out8(PIC2_COMMAND, PIC_EOI);
    larativa_out8(PIC1_COMMAND, PIC_EOI);
}

static void print_exception(const larativa_interrupt_frame_t *frame, uint64_t cr2_snapshot) {
    larativa_serial_write("\n[LARATIVA KERNEL PANIC] Unhandled CPU exception\n");
    larativa_serial_write("  vector    = "); larativa_serial_write_u64(frame->vector); larativa_serial_write("\n");
    larativa_serial_write("  error     = "); larativa_serial_write_hex64(frame->error_code); larativa_serial_write("\n");
    if (frame->vector == 14u) {
        uint64_t fault_address = cr2_snapshot;
        larativa_serial_write("  CR2       = "); larativa_serial_write_hex64(fault_address); larativa_serial_write("\n");
        if (larativa_guarded_stack_is_guard_address(fault_address))
            larativa_serial_write("  cause     = GUARDED STACK PAGE HIT (registered guarded-stack page; no exact current-task overflow match)\n");
        larativa_serial_write("  PF bits   = ");
        larativa_serial_write((frame->error_code & 1ULL) ? "protection violation " : "not-present ");
        larativa_serial_write((frame->error_code & 2ULL) ? "write " : "read ");
        larativa_serial_write((frame->error_code & 4ULL) ? "user " : "supervisor ");
        larativa_serial_write("\n");
    }
    larativa_serial_write("  RIP       = "); larativa_serial_write_hex64(frame->rip); larativa_serial_write("\n");
    larativa_serial_write("  CS        = "); larativa_serial_write_hex64(frame->cs); larativa_serial_write("\n");
    larativa_serial_write("  RFLAGS    = "); larativa_serial_write_hex64(frame->rflags); larativa_serial_write("\n");
    larativa_serial_write("  RAX       = "); larativa_serial_write_hex64(frame->rax); larativa_serial_write("\n");
    larativa_serial_write("  RBX       = "); larativa_serial_write_hex64(frame->rbx); larativa_serial_write("\n");
    larativa_serial_write("  RCX       = "); larativa_serial_write_hex64(frame->rcx); larativa_serial_write("\n");
    larativa_serial_write("  RDX       = "); larativa_serial_write_hex64(frame->rdx); larativa_serial_write("\n");
    larativa_serial_write("  RBP       = "); larativa_serial_write_hex64(frame->rbp); larativa_serial_write("\n");
    larativa_serial_write("  saved RSP = "); larativa_serial_write_hex64(frame->rsp); larativa_serial_write("\n");
    larativa_serial_write("  saved SS  = "); larativa_serial_write_hex64(frame->ss); larativa_serial_write("\n");
    larativa_serial_write("System halted to preserve diagnostic state.\n");
}

static void print_actual_stack_overflow(const larativa_interrupt_frame_t *frame,
                                         uint64_t cr2_snapshot, uint64_t handler_rsp,
                                         const larativa_guarded_stack_info_t *guard,
                                         const larativa_scheduler_task_snapshot_t *task,
                                         uint64_t ist4_base, uint64_t ist4_top) {
    larativa_serial_write("\n[LARATIVA KERNEL PANIC] Exact guarded task kernel stack overflow\n");
    larativa_serial_write("[KERNEL] Exact guarded task-kernel-stack overflow detected\n");
    larativa_serial_write("  owner id/name = "); larativa_serial_write_u64(task->task_id);
    larativa_serial_write("/"); larativa_serial_write(task->name);
    larativa_serial_write("\n  kind/tag = task-kernel-stack/"); larativa_serial_write(guard->allocation_tag);
    larativa_serial_write("\n  stack = ["); larativa_serial_write_hex64(guard->stack_base);
    larativa_serial_write(","); larativa_serial_write_hex64(guard->stack_top);
    larativa_serial_write(") low_guard="); larativa_serial_write_hex64(guard->guard_low);
    larativa_serial_write(" high_guard="); larativa_serial_write_hex64(guard->guard_high);
    larativa_serial_write("\n  vector/error = "); larativa_serial_write_u64(frame->vector);
    larativa_serial_write("/"); larativa_serial_write_hex64(frame->error_code);
    larativa_serial_write(" CR2="); larativa_serial_write_hex64(cr2_snapshot);
    larativa_serial_write("\n  RIP="); larativa_serial_write_hex64(frame->rip);
    larativa_serial_write(" saved_RSP="); larativa_serial_write_hex64(frame->rsp);
    larativa_serial_write(" handler_RSP="); larativa_serial_write_hex64(handler_rsp);
    larativa_serial_write("\n  IST4=["); larativa_serial_write_hex64(ist4_base);
    larativa_serial_write(","); larativa_serial_write_hex64(ist4_top);
    larativa_serial_write(") pages="); larativa_serial_write_u64(4u);
    larativa_serial_write("\n");
#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_TEST
    larativa_actual_stack_overflow_accounting_t accounting;
    if (larativa_actual_stack_overflow_test_get_accounting(&accounting)) {
        larativa_serial_write("[INFO] STACK_OVERFLOW_ACCOUNTING free_before=");
        larativa_serial_write_u64(accounting.free_before);
        larativa_serial_write(" free_after_create="); larativa_serial_write_u64(accounting.free_after_create);
        larativa_serial_write(" alloc_count_before="); larativa_serial_write_u64(accounting.alloc_count_before);
        larativa_serial_write(" alloc_count_after="); larativa_serial_write_u64(accounting.alloc_count_after);
        larativa_serial_write(" task_stack_tag_before="); larativa_serial_write_u64(accounting.task_stack_tag_before);
        larativa_serial_write(" task_stack_tag_after="); larativa_serial_write_u64(accounting.task_stack_tag_after);
        larativa_serial_write("\n");
    }
    larativa_serial_write("[PASS] ACTUAL_STACK_OVERFLOW_DETECTED owner=");
    larativa_serial_write_u64(task->task_id);
    larativa_serial_write(" cr2="); larativa_serial_write_hex64(cr2_snapshot);
    larativa_serial_write(" rip="); larativa_serial_write_hex64(frame->rip);
    larativa_serial_write(" saved_rsp="); larativa_serial_write_hex64(frame->rsp);
    larativa_serial_write(" handler_rsp="); larativa_serial_write_hex64(handler_rsp);
    larativa_serial_write("\n");
#endif
#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_TEST
    larativa_serial_write("[PANIC] ACTUAL_STACK_OVERFLOW_FAIL_CLOSED; task will not resume and stack will not be reclaimed\n");
#else
    larativa_serial_write("[PANIC] KERNEL_TASK_STACK_OVERFLOW_FAIL_CLOSED; task will not resume and stack will not be reclaimed\n");
#endif
}

static bool actual_stack_overflow_matches(const larativa_interrupt_frame_t *frame,
                                          uint64_t cr2_snapshot, uint64_t handler_rsp,
                                          larativa_guarded_stack_info_t *out_guard,
                                          larativa_scheduler_task_snapshot_t *out_task,
                                          uint64_t *out_ist4_base, uint64_t *out_ist4_top) {
    if (!frame || !out_guard || !out_task || !out_ist4_base || !out_ist4_top ||
        frame->vector != 14u || (frame->cs & 3u) != 0u) return false;
    if (!larativa_guarded_stack_lookup_guard(cr2_snapshot, out_guard) ||
        !larativa_scheduler_get_current_task_snapshot(out_task) ||
        !larativa_ist_page_fault_stack_bounds(out_ist4_base, out_ist4_top)) return false;
    larativa_actual_stack_overflow_frame_t sample;
    sample.vector = frame->vector; sample.cs = frame->cs;
    sample.error_code = frame->error_code; sample.cr2 = cr2_snapshot;
    sample.rip = frame->rip; sample.saved_rsp = frame->rsp;
    sample.handler_rsp = handler_rsp; sample.ist4_base = *out_ist4_base;
    sample.ist4_top = *out_ist4_top; sample.guard_lookup_found = true;
    sample.guard = *out_guard; sample.current_task_id = out_task->task_id;
    sample.current_task_running = out_task->running;
    for (uint32_t i = 0; i < LARATIVA_STACK_OWNER_NAME_MAX; ++i) {
        sample.current_task_name[i] = out_task->name[i];
        if (out_task->name[i] == '\0') break;
    }
    sample.current_stack = out_task->kernel_stack;
    return larativa_actual_stack_overflow_classify(&sample);
}

larativa_interrupt_frame_t *LARATIVA_MS_ABI larativa_interrupt_dispatch(
    larativa_interrupt_frame_t *frame, uint64_t handler_rsp) {
#ifndef LARATIVA_IST_FOUNDATION_TEST
    (void)handler_rsp;
#endif
    uint64_t cr2_snapshot = (frame && frame->vector == 14u) ? larativa_read_cr2() : 0u;
    if (!frame) fatal_halt();

    /* INT3 is an intentional, recoverable breakpoint used during bring-up. */
    if (frame->vector == 3u) {
        larativa_serial_write("[DEBUG] Breakpoint exception (#BP) received and returned.\n");
        return frame;
    }

    /* 0x80 is a DPL3-controlled syscall gate; ring-0 smoke calls simply return. */
    if (frame->vector == 0x80u) {
        if ((frame->cs & 3u) == 3u) return larativa_syscall_dispatch(frame);
        return frame;
    }

    /* 0x81 is a kernel-only cooperative yield and task-exit vector. */
    if (frame->vector == 0x81u) return larativa_scheduler_yield_from_interrupt(frame);

    /* Local APIC periodic timer: acknowledge before selecting another context. */
    if (frame->vector == LARATIVA_LAPIC_TIMER_VECTOR) {
        larativa_lapic_eoi();
        /* Keep the 24-bit ACPI PM timer extended across wraps even when idle. */
        larativa_clock_update();
        return larativa_scheduler_on_timer(frame);
    }

    /* PS/2 keyboard/mouse handlers only drain controller bytes and queue raw input. */
    if (frame->vector == LARATIVA_IOAPIC_VECTOR_KEYBOARD ||
        frame->vector == LARATIVA_IOAPIC_VECTOR_MOUSE) {
        larativa_ps2_handle_irq((uint8_t)frame->vector);
        larativa_lapic_eoi();
        return frame;
    }

#ifdef LARATIVA_IST_FOUNDATION_TEST
    /* The test classifier requires handler RSP inside IST4 and saved RSP outside it. */
    if (frame->vector == 14u && (frame->cs & 3u) == 0u) {
        uint64_t recovery_rip = 0;
        if (larativa_ist_foundation_try_recover(frame, handler_rsp, cr2_snapshot, &recovery_rip)) {
            frame->rip = recovery_rip;
            return frame;
        }
    }
#endif

#ifdef LARATIVA_GUARDED_STACK_FAULT_TEST
    /* Recover only the exact one-shot supervisor Page Fault from the active test probe. */
    if (frame->vector == 14u && (frame->cs & 3u) == 0u) {
        uint64_t recovery_rip = 0;
        if (larativa_guarded_stack_fault_try_recover(frame->vector, frame->cs,
                cr2_snapshot, frame->error_code, frame->rip, &recovery_rip)) {
            frame->rip = recovery_rip;
            return frame;
        }
    }
#endif

    /* Exact kernel task-stack overflow is fail-closed; this path never schedules or reaps. */
    if (frame->vector == 14u && (frame->cs & 3u) == 0u) {
        larativa_guarded_stack_info_t guard;
        larativa_scheduler_task_snapshot_t task;
        uint64_t ist4_base = 0u, ist4_top = 0u;
        if (actual_stack_overflow_matches(frame, cr2_snapshot, handler_rsp,
                &guard, &task, &ist4_base, &ist4_top)) {
            print_actual_stack_overflow(frame, cr2_snapshot, handler_rsp,
                                        &guard, &task, ist4_base, ist4_top);
            fatal_halt();
        }
    }

    /* User-mode faults are security events and terminate only the offending task. */
    if (frame->vector < 32u && (frame->cs & 3u) == 3u &&
        frame->vector != 2u && frame->vector != 8u && frame->vector != 18u) {
        uint32_t task_id = larativa_scheduler_current_task_id();
        uint32_t violation = LARATIVA_SECURITY_USER_EXCEPTION;
        uint64_t fault_address = frame->rip;
        if (frame->vector == 14u) {
            violation = LARATIVA_SECURITY_USER_PAGE_FAULT;
            fault_address = cr2_snapshot;
        } else if (frame->vector == 13u) {
            violation = LARATIVA_SECURITY_USER_GENERAL_PROTECTION;
        }
        larativa_security_log_event(task_id, violation, fault_address,
                                    (frame->vector << 32) | (frame->error_code & 0xFFFFFFFFULL),
                                    "TERMINATE_TASK");
        larativa_serial_write("[PROC-FAULT] Ring-3 process fault; terminating task. vector=");
        larativa_serial_write_u64(frame->vector);
        if (frame->vector == 14u) {
            larativa_serial_write(" cr2=");
            larativa_serial_write_hex64(cr2_snapshot);
        }
        larativa_serial_write(" rip=");
        larativa_serial_write_hex64(frame->rip);
        larativa_serial_write("\n");
        return larativa_scheduler_exit_current_from_interrupt(frame);
    }

    /* Local APIC spurious vector must not receive an EOI. */
    if (frame->vector == 0xFFu) return frame;

    /* Legacy PIC IRQs are remapped to vectors 32..47 and remain masked. */
    if (frame->vector >= PIC1_OFFSET && frame->vector < (PIC2_OFFSET + 8u)) {
        pic_send_eoi(frame->vector);
        return frame;
    }

    /* M5 external-vector range: acknowledge safely until a device ISR is registered. */
    if (frame->vector >= 0x50u && frame->vector <= 0xDFu) {
        larativa_lapic_eoi();
        return frame;
    }

    print_exception(frame, cr2_snapshot);
    fatal_halt();
}
