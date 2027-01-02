#ifndef LARATIVA_ACTUAL_STACK_OVERFLOW_FAULT_H
#define LARATIVA_ACTUAL_STACK_OVERFLOW_FAULT_H

#include "memory.h"

/* Page Fault error code for supervisor write to a not-present page. */
#define LARATIVA_STACK_OVERFLOW_PF_WRITE_NOT_PRESENT 0x2ULL
#define LARATIVA_STACK_OVERFLOW_TASK_TAG "task-kernel-stack"

typedef struct {
    uint64_t vector;
    uint64_t cs;
    uint64_t error_code;
    uint64_t cr2;
    uint64_t rip;
    uint64_t saved_rsp;
    uint64_t handler_rsp;
    uint64_t ist4_base;
    uint64_t ist4_top;
    bool guard_lookup_found;
    larativa_guarded_stack_info_t guard;
    uint32_t current_task_id;
    bool current_task_running;
    char current_task_name[LARATIVA_STACK_OWNER_NAME_MAX];
    larativa_guarded_stack_t current_stack;
} larativa_actual_stack_overflow_frame_t;

static inline bool larativa_stack_overflow_text_equal(const char *left, const char *right) {
    if (!left || !right) return false;
    while (*left && *right && *left == *right) { ++left; ++right; }
    return *left == *right;
}

/*
 * Pure classifier. It performs no lookup, allocation, locking, mutation, or
 * scheduler action; its inputs are immutable snapshots captured by the caller.
 */
static inline bool larativa_actual_stack_overflow_classify(
    const larativa_actual_stack_overflow_frame_t *frame) {
    if (!frame || frame->vector != 14u || (frame->cs & 3u) != 0u ||
        frame->error_code != LARATIVA_STACK_OVERFLOW_PF_WRITE_NOT_PRESENT ||
        !frame->guard_lookup_found || !frame->current_task_running ||
        frame->current_task_id == LARATIVA_STACK_OWNER_ID_NONE)
        return false;

    const larativa_guarded_stack_info_t *guard = &frame->guard;
    const larativa_guarded_stack_t *current = &frame->current_stack;
    if (guard->kind != LARATIVA_STACK_KIND_TASK_KERNEL ||
        guard->owner_task_id != frame->current_task_id ||
        !larativa_stack_overflow_text_equal(guard->owner_name, frame->current_task_name) ||
        !larativa_stack_overflow_text_equal(guard->allocation_tag, LARATIVA_STACK_OVERFLOW_TASK_TAG) ||
        !guard->low_guard_hit || guard->high_guard_hit ||
        !current->active || !current->mapped ||
        current->guard_low != guard->guard_low ||
        current->stack_base != guard->stack_base ||
        current->stack_top != guard->stack_top ||
        current->guard_high != guard->guard_high ||
        current->physical_base != guard->physical_base ||
        current->page_count != guard->page_count) return false;

    if (guard->stack_base != guard->guard_low + LARATIVA_PAGE_SIZE ||
        guard->guard_high != guard->stack_top ||
        frame->cr2 < guard->guard_low ||
        frame->cr2 >= guard->guard_low + LARATIVA_PAGE_SIZE ||
        frame->saved_rsp != frame->cr2 ||
        frame->saved_rsp < guard->guard_low ||
        frame->saved_rsp >= guard->stack_base) return false;

    if (frame->ist4_top <= frame->ist4_base ||
        frame->handler_rsp < frame->ist4_base ||
        frame->handler_rsp >= frame->ist4_top) return false;

    return true;
}

#endif
