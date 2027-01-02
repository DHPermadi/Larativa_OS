#include "actual_stack_overflow_test.h"
#include "memory.h"
#include "../sched/scheduler.h"
#include "../arch/x86_64/cpu.h"
#include "../include/larativa_kernel.h"

extern void LARATIVA_MS_ABI larativa_actual_stack_overflow_recurse(uint64_t depth) LARATIVA_NORETURN;
#if defined(LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER) || defined(LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD)
extern void LARATIVA_MS_ABI larativa_actual_stack_overflow_write_address(uint64_t address);
extern uint8_t larativa_actual_stack_overflow_write_fault[];
#endif
extern uint8_t larativa_actual_stack_overflow_probe_fault[];

static larativa_actual_stack_overflow_accounting_t g_accounting;
static uint32_t g_probe_task_id = UINT32_MAX;
#if defined(LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER) || defined(LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD)
static uint64_t g_fault_target;
#endif
static bool g_accounting_ready;

#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER
static void LARATIVA_MS_ABI overflow_decoy_task(void *argument) {
    (void)argument;
    for (;;) __asm__ __volatile__("sti; hlt" ::: "memory");
}
#endif

static void LARATIVA_MS_ABI overflow_probe_task(void *argument) {
    (void)argument;
#if defined(LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER) || defined(LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD)
    larativa_actual_stack_overflow_write_address(g_fault_target);
#else
    larativa_actual_stack_overflow_recurse(1u);
#endif
    larativa_cli();
    for (;;) larativa_hlt();
}

bool larativa_actual_stack_overflow_test_get_accounting(
    larativa_actual_stack_overflow_accounting_t *out_accounting) {
    if (!out_accounting || !g_accounting_ready) return false;
    *out_accounting = g_accounting;
    return true;
}

bool larativa_actual_stack_overflow_test_prepare(void) {
    larativa_memory_stats_t before = {0}, after = {0};
    larativa_guarded_stack_t probe_stack = {0};
#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER
    larativa_guarded_stack_t decoy_stack = {0};
    uint32_t decoy_task_id = UINT32_MAX;
#endif

    larativa_phys_get_stats(&before);
    g_accounting.free_before = before.free_bytes;
    g_accounting.alloc_count_before = before.allocation_count;
    g_accounting.task_stack_tag_before = larativa_phys_active_tag_count("task-kernel-stack");

#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER
    decoy_task_id = larativa_scheduler_create_task("stack-overflow-decoy",
        overflow_decoy_task, NULL, 4u);
    if (decoy_task_id == UINT32_MAX ||
        !larativa_scheduler_get_task_stack_snapshot(decoy_task_id, &decoy_stack) ||
        decoy_stack.page_count != 4u || !decoy_stack.active || !decoy_stack.mapped) {
        larativa_serial_write("[FAIL] STACK_OVERFLOW decoy task/stack preparation failed.\n");
        return false;
    }
    g_fault_target = decoy_stack.guard_low;
#endif

    g_probe_task_id = larativa_scheduler_create_task("stack-overflow-probe",
        overflow_probe_task, NULL, 4u);
    if (g_probe_task_id == UINT32_MAX ||
        !larativa_scheduler_get_task_stack_snapshot(g_probe_task_id, &probe_stack) ||
        probe_stack.page_count != 4u || !probe_stack.active || !probe_stack.mapped ||
        probe_stack.stack_top - probe_stack.stack_base != 4u * LARATIVA_PAGE_SIZE) {
        larativa_serial_write("[FAIL] STACK_OVERFLOW probe task/4-page stack preparation failed.\n");
        return false;
    }

#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD
    g_fault_target = probe_stack.guard_high;
#endif

    larativa_phys_get_stats(&after);
    g_accounting.free_after_create = after.free_bytes;
    g_accounting.alloc_count_after = after.allocation_count;
    g_accounting.task_stack_tag_after = larativa_phys_active_tag_count("task-kernel-stack");
    g_accounting_ready = true;

    uint64_t expected_tag_delta =
        1u
#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER
        + 1u
#endif
        ;
    if (g_accounting.task_stack_tag_after != g_accounting.task_stack_tag_before + expected_tag_delta ||
        g_accounting.alloc_count_after <= g_accounting.alloc_count_before ||
        g_accounting.free_before <= g_accounting.free_after_create) {
        larativa_serial_write("[FAIL] STACK_OVERFLOW task-stack allocation accounting mismatch.\n");
        return false;
    }

    larativa_serial_write("[INFO] STACK_OVERFLOW_PROBE_ARMED task=");
    larativa_serial_write_u64(g_probe_task_id);
    larativa_serial_write(" name=stack-overflow-probe kind=task-kernel-stack tag=task-kernel-stack pages=4 stack_base=");
    larativa_serial_write_hex64(probe_stack.stack_base);
    larativa_serial_write(" stack_top=");
    larativa_serial_write_hex64(probe_stack.stack_top);
    larativa_serial_write(" low_guard=");
    larativa_serial_write_hex64(probe_stack.guard_low);
    larativa_serial_write(" high_guard=");
    larativa_serial_write_hex64(probe_stack.guard_high);
#if defined(LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER)
    larativa_serial_write(" mode=wrong-owner target_task=");
    larativa_serial_write_u64(decoy_task_id);
    larativa_serial_write(" target_guard=");
    larativa_serial_write_hex64(g_fault_target);
    larativa_serial_write(" expected_probe_rip=");
    larativa_serial_write_hex64((uint64_t)(uintptr_t)larativa_actual_stack_overflow_write_fault);
#elif defined(LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD)
    larativa_serial_write(" mode=active-high-guard target_guard=");
    larativa_serial_write_hex64(g_fault_target);
    larativa_serial_write(" expected_probe_rip=");
    larativa_serial_write_hex64((uint64_t)(uintptr_t)larativa_actual_stack_overflow_write_fault);
#else
    larativa_serial_write(" mode=actual-low-guard expected_probe_rip=");
    larativa_serial_write_hex64((uint64_t)(uintptr_t)larativa_actual_stack_overflow_probe_fault);
#endif
    larativa_serial_write(" free_before=");
    larativa_serial_write_u64(g_accounting.free_before);
    larativa_serial_write(" free_after_create=");
    larativa_serial_write_u64(g_accounting.free_after_create);
    larativa_serial_write(" task_stack_tag_before=");
    larativa_serial_write_u64(g_accounting.task_stack_tag_before);
    larativa_serial_write(" task_stack_tag_after=");
    larativa_serial_write_u64(g_accounting.task_stack_tag_after);
    larativa_serial_write("\n");

    return true;
}
