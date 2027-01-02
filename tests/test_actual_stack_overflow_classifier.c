#include "../kernel/mm/actual_stack_overflow_fault.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

static larativa_actual_stack_overflow_frame_t make_valid(void) {
    larativa_actual_stack_overflow_frame_t f = {0};
    f.vector = 14;
    f.cs = 0x08;
    f.error_code = LARATIVA_STACK_OVERFLOW_PF_WRITE_NOT_PRESENT;
    f.cr2 = 0xFFFF900000000FF0ULL;
    f.rip = 0x10001000ULL;
    f.saved_rsp = f.cr2;
    f.handler_rsp = 0xFFFF900000009000ULL;
    f.ist4_base = 0xFFFF900000008000ULL;
    f.ist4_top = 0xFFFF90000000C000ULL;
    f.guard_lookup_found = true;
    f.guard.guard_low = 0xFFFF900000000000ULL;
    f.guard.stack_base = 0xFFFF900000001000ULL;
    f.guard.stack_top = 0xFFFF900000005000ULL;
    f.guard.guard_high = f.guard.stack_top;
    f.guard.physical_base = 0x200000ULL;
    f.guard.page_count = 4;
    f.guard.kind = LARATIVA_STACK_KIND_TASK_KERNEL;
    f.guard.owner_task_id = 7;
    f.guard.low_guard_hit = true;
    f.guard.high_guard_hit = false;
    strcpy(f.guard.owner_name, "stack-overflow-probe");
    strcpy(f.guard.allocation_tag, LARATIVA_STACK_OVERFLOW_TASK_TAG);
    f.current_task_id = 7;
    f.current_task_running = true;
    __builtin_strcpy(f.current_task_name, "stack-overflow-probe");
    f.current_stack.guard_low = f.guard.guard_low;
    f.current_stack.stack_base = f.guard.stack_base;
    f.current_stack.stack_top = f.guard.stack_top;
    f.current_stack.guard_high = f.guard.guard_high;
    f.current_stack.physical_base = f.guard.physical_base;
    f.current_stack.page_count = f.guard.page_count;
    f.current_stack.active = true;
    f.current_stack.mapped = true;
    return f;
}

int main(void) {
    larativa_actual_stack_overflow_frame_t f = make_valid();
    assert(larativa_actual_stack_overflow_classify(&f));

    f.current_task_id++; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.guard.owner_task_id++; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.guard.kind = LARATIVA_STACK_KIND_GENERIC; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.guard.kind = LARATIVA_STACK_KIND_IST_PAGE_FAULT; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.current_task_running = false; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.current_task_user_mode = true; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.guard.low_guard_hit = false; f.guard.high_guard_hit = true; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.guard_lookup_found = false; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.cr2 = f.guard.stack_base + 0x20; f.saved_rsp = f.cr2; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.vector = 13; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.cs = 0x23; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.error_code = 0; assert(!larativa_actual_stack_overflow_classify(&f)); /* read */
    f = make_valid(); f.error_code = 3; assert(!larativa_actual_stack_overflow_classify(&f)); /* protection */
    f = make_valid(); f.error_code = 6; assert(!larativa_actual_stack_overflow_classify(&f)); /* user write */
    f = make_valid(); f.error_code = 0xA; assert(!larativa_actual_stack_overflow_classify(&f)); /* reserved bit */
    f = make_valid(); f.handler_rsp = f.ist4_base - 8; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.handler_rsp = f.ist4_top; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.saved_rsp++; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.current_stack.guard_low++; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.guard.owner_name[0] = 'x'; assert(!larativa_actual_stack_overflow_classify(&f));
    f = make_valid(); f.guard.allocation_tag[0] = 'x'; assert(!larativa_actual_stack_overflow_classify(&f));
    puts("PASS: actual task-stack overflow classifier exact owner/kind/state/guard/vector/CPL/write/IST/RSP cases");
    return 0;
}
