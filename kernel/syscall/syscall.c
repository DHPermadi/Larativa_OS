#include "syscall.h"
#include "../mm/memory.h"
#include "../sched/scheduler.h"
#include "../include/larativa_kernel.h"

#define LARATIVA_SYS_EXIT 0u
#define LARATIVA_SYS_WRITE 1u
#define LARATIVA_SYS_GETPID 2u
#define LARATIVA_SYS_YIELD 3u
#define LARATIVA_SYS_WRITE_MAX 240u

static void write_user_bytes(uint64_t address, uint64_t length) {
    char buffer[LARATIVA_SYS_WRITE_MAX + 1u];
    const volatile char *source = (const volatile char *)(uintptr_t)address;
    for (uint64_t i = 0; i < length; ++i) buffer[i] = source[i];
    buffer[length] = '\0';
    larativa_serial_write(buffer);
}

larativa_interrupt_frame_t *larativa_syscall_dispatch(larativa_interrupt_frame_t *frame) {
    if (!frame || (frame->cs & 3u) != 3u) return frame;
    switch ((uint32_t)frame->rax) {
        case LARATIVA_SYS_EXIT:
            return larativa_scheduler_exit_current_from_interrupt(frame);
        case LARATIVA_SYS_WRITE:
            if (frame->rsi == 0) {
                frame->rax = 0;
            } else if (frame->rsi > LARATIVA_SYS_WRITE_MAX ||
                !larativa_vmm_space_user_range(larativa_vmm_current_root(), frame->rdi, frame->rsi, false, false)) {
                frame->rax = (uint64_t)-14; /* -EFAULT */
            } else {
                write_user_bytes(frame->rdi, frame->rsi);
                frame->rax = frame->rsi;
            }
            return frame;
        case LARATIVA_SYS_GETPID:
            frame->rax = larativa_scheduler_current_task_id();
            return frame;
        case LARATIVA_SYS_YIELD:
            return larativa_scheduler_yield_from_interrupt(frame);
        default:
            frame->rax = (uint64_t)-38; /* -ENOSYS */
            return frame;
    }
}
