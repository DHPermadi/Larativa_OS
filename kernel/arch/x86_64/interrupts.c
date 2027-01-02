#include "larativa_kernel.h"
#include "cpu.h"
#include "../../mm/memory.h"
#include "apic.h"
#include "../../sched/scheduler.h"
#include "../../gui/input.h"
#include "ioapic.h"
#include "../../syscall/syscall.h"
#include "ist.h"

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

static void print_exception(const larativa_interrupt_frame_t *frame) {
    larativa_serial_write("\n[LARATIVA KERNEL PANIC] Unhandled CPU exception\n");
    larativa_serial_write("  vector    = "); larativa_serial_write_u64(frame->vector); larativa_serial_write("\n");
    larativa_serial_write("  error     = "); larativa_serial_write_hex64(frame->error_code); larativa_serial_write("\n");
    if (frame->vector == 14u) {
        uint64_t fault_address = larativa_read_cr2();
        larativa_serial_write("  CR2       = "); larativa_serial_write_hex64(fault_address); larativa_serial_write("\n");
        if (larativa_guarded_stack_is_guard_address(fault_address))
            larativa_serial_write("  cause     = GUARDED STACK PAGE HIT (possible stack overflow/underflow)\n");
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

larativa_interrupt_frame_t *LARATIVA_MS_ABI larativa_interrupt_dispatch(
    larativa_interrupt_frame_t *frame, uint64_t handler_rsp) {
#ifndef LARATIVA_IST_FOUNDATION_TEST
    (void)handler_rsp;
#endif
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
        if (larativa_ist_foundation_try_recover(frame, handler_rsp, &recovery_rip)) {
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
                larativa_read_cr2(), frame->error_code, frame->rip, &recovery_rip)) {
            frame->rip = recovery_rip;
            return frame;
        }
    }
#endif

    /* User-mode faults are security events and terminate only the offending task. */
    if (frame->vector < 32u && (frame->cs & 3u) == 3u &&
        frame->vector != 2u && frame->vector != 8u && frame->vector != 18u) {
        uint32_t task_id = larativa_scheduler_current_task_id();
        uint32_t violation = LARATIVA_SECURITY_USER_EXCEPTION;
        uint64_t fault_address = frame->rip;
        if (frame->vector == 14u) {
            violation = LARATIVA_SECURITY_USER_PAGE_FAULT;
            fault_address = larativa_read_cr2();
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
            larativa_serial_write_hex64(larativa_read_cr2());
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

    print_exception(frame);
    fatal_halt();
}
