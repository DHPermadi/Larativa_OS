#include "memory.h"
#include "../include/larativa_kernel.h"

#define LARATIVA_STACK_ARENA_BASE 0xFFFF900000000000ULL
#define LARATIVA_STACK_VM_FLAGS (LARATIVA_VM_WRITE)

#define LARATIVA_MAX_GUARDED_STACKS 64u
typedef struct { uint64_t low; uint64_t high; bool active; } guard_record_t;
static guard_record_t g_guard_records[LARATIVA_MAX_GUARDED_STACKS];

static int register_guard(uint64_t low, uint64_t high) {
    for (uint32_t i = 0; i < LARATIVA_MAX_GUARDED_STACKS; ++i) {
        if (!g_guard_records[i].active) {
            g_guard_records[i].low = low;
            g_guard_records[i].high = high;
            g_guard_records[i].active = true;
            return (int)i;
        }
    }
    return -1;
}

static bool find_stack_slot(uint64_t slot_bytes, uint64_t *out_low_guard) {
    if (!out_low_guard || slot_bytes == 0) return false;
    uint64_t candidate = LARATIVA_STACK_ARENA_BASE;
    for (uint32_t pass = 0; pass <= LARATIVA_MAX_GUARDED_STACKS; ++pass) {
        if (candidate > UINT64_MAX - slot_bytes) return false;
        uint64_t candidate_end = candidate + slot_bytes;
        bool moved = false;
        for (uint32_t i = 0; i < LARATIVA_MAX_GUARDED_STACKS; ++i) {
            if (!g_guard_records[i].active) continue;
            uint64_t active_end = g_guard_records[i].high + LARATIVA_PAGE_SIZE;
            if (candidate < active_end && g_guard_records[i].low < candidate_end) {
                candidate = active_end;
                moved = true;
                break;
            }
        }
        if (!moved) { *out_low_guard = candidate; return true; }
    }
    return false;
}

bool larativa_guarded_stack_create_tagged(uint64_t page_count, const char *allocation_tag,
                                           bool persistent, larativa_guarded_stack_t *out_stack) {
    if (!out_stack || !allocation_tag || allocation_tag[0] == '\0' ||
        page_count == 0 || page_count > 65536ULL) return false;
    out_stack->active = false;

    if (page_count > (UINT64_MAX / LARATIVA_PAGE_SIZE) - 2ULL) return false;
    uint64_t slot_pages = page_count + 2ULL;
    uint64_t slot_bytes = slot_pages * LARATIVA_PAGE_SIZE;
    uint64_t low_guard = 0;
    if (!find_stack_slot(slot_bytes, &low_guard)) return false;

    uint64_t physical = larativa_phys_alloc_pages(page_count, 1, allocation_tag, persistent);
    if (!physical) return false;

    uint64_t stack_base = low_guard + LARATIVA_PAGE_SIZE;
    uint64_t stack_top = stack_base + page_count * LARATIVA_PAGE_SIZE;
    uint64_t high_guard = stack_top;

    if (!larativa_vmm_map_range(stack_base, physical, page_count, LARATIVA_STACK_VM_FLAGS)) {
        (void)larativa_phys_free_pages(physical, page_count);
        return false;
    }

    if (register_guard(low_guard, high_guard) < 0) {
        (void)larativa_vmm_unmap_range(stack_base, page_count);
        (void)larativa_phys_free_pages(physical, page_count);
        return false;
    }

    out_stack->guard_low = low_guard;
    out_stack->stack_base = stack_base;
    out_stack->stack_top = stack_top;
    out_stack->guard_high = high_guard;
    out_stack->physical_base = physical;
    out_stack->page_count = page_count;
    out_stack->active = true;
    out_stack->mapped = true;
    return true;
}

bool larativa_guarded_stack_create(uint64_t page_count, larativa_guarded_stack_t *out_stack) {
    return larativa_guarded_stack_create_tagged(page_count, "guarded-stack", false, out_stack);
}

bool larativa_guarded_stack_destroy(larativa_guarded_stack_t *stack) {
    if (!stack || !stack->active) return false;
    if (stack->mapped) {
        if (!larativa_vmm_unmap_range(stack->stack_base, stack->page_count)) return false;
        stack->mapped = false;
    }
    if (stack->physical_base &&
        !larativa_phys_free_pages(stack->physical_base, stack->page_count)) return false;
    for (uint32_t i = 0; i < LARATIVA_MAX_GUARDED_STACKS; ++i) {
        if (g_guard_records[i].active && g_guard_records[i].low == stack->guard_low &&
            g_guard_records[i].high == stack->guard_high) {
            g_guard_records[i].active = false;
            break;
        }
    }
    stack->active = false;
    stack->mapped = false;
    stack->guard_low = 0;
    stack->stack_base = 0;
    stack->stack_top = 0;
    stack->guard_high = 0;
    stack->physical_base = 0;
    stack->page_count = 0;
    return true;
}

static bool guard_record_matches(const larativa_guarded_stack_t *stack) {
    for (uint32_t i = 0; i < LARATIVA_MAX_GUARDED_STACKS; ++i)
        if (g_guard_records[i].active && g_guard_records[i].low == stack->guard_low &&
            g_guard_records[i].high == stack->guard_high) return true;
    return false;
}

bool larativa_guarded_stack_verify(const larativa_guarded_stack_t *stack) {
    if (!stack || !stack->active || !stack->mapped || !stack->page_count ||
        stack->stack_top <= stack->stack_base ||
        stack->stack_top - stack->stack_base != stack->page_count * LARATIVA_PAGE_SIZE ||
        stack->stack_base != stack->guard_low + LARATIVA_PAGE_SIZE ||
        stack->guard_high != stack->stack_top || !guard_record_matches(stack)) return false;
    uint64_t ignored = 0;
    if (larativa_vmm_translate(stack->guard_low, &ignored, NULL)) return false;
    if (larativa_vmm_translate(stack->guard_high, &ignored, NULL)) return false;
    for (uint64_t page = 0; page < stack->page_count; ++page) {
        uint64_t translated = 0;
        if (!larativa_vmm_translate(stack->stack_base + page * LARATIVA_PAGE_SIZE,
                                   &translated, NULL) ||
            translated != stack->physical_base + page * LARATIVA_PAGE_SIZE) return false;
    }
    return true;
}

bool larativa_guarded_stack_is_guard_address(uint64_t fault_address) {
    for (uint32_t i = 0; i < LARATIVA_MAX_GUARDED_STACKS; ++i) {
        if (!g_guard_records[i].active) continue;
        if ((fault_address >= g_guard_records[i].low &&
             fault_address < g_guard_records[i].low + LARATIVA_PAGE_SIZE) ||
            (fault_address >= g_guard_records[i].high &&
             fault_address < g_guard_records[i].high + LARATIVA_PAGE_SIZE)) return true;
    }
    return false;
}
