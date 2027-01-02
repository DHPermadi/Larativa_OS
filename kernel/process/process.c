#include "process.h"
#include "elf64.h"
#ifdef LARATIVA_PROCESS_REAPER_ELF_STRESS
#include "elf_reaper_image.h"
#endif
#include "../mm/memory.h"
#include "../sched/scheduler.h"
#include "../include/larativa_kernel.h"
#include "../arch/x86_64/cpu.h"

#define USER_CODE_OFFSET  0x0000000000000000ULL
#define USER_STACK_OFFSET 0x0000000000010000ULL
/* Intentional concurrent-user-process limit: the VMM root registry is also 16. */
#define LARATIVA_MAX_PROCESS_RECORDS 16u
#define LARATIVA_REAPER_STRESS_CYCLES 1000u
#define LARATIVA_REAPER_BOOT_DRAIN_MAX_TICKS 2000u
#define LARATIVA_REAPER_BOOT_DRAIN_MAX_YIELDS 2000000u
#define LARATIVA_PROCESS_MAX_ELF_PAGES (LARATIVA_ELF64_MAX_LOAD_PAGES + LARATIVA_ELF64_STACK_PAGES)

typedef struct {
    uint64_t virtual_address;
    uint64_t physical_address;
    bool allocated;
    bool mapped;
} larativa_process_page_t;

extern const uint8_t larativa_user_demo_start[];
extern const uint8_t larativa_user_demo_end[];

typedef struct {
    bool used;
    bool active;
    bool code_allocated;
    bool stack_allocated;
    bool root_created;
    bool code_mapped;
    bool stack_mapped;
    uint32_t task_id;
    uint64_t root;
    uint64_t code_phys;
    uint64_t stack_phys;
    uint64_t code_va;
    uint64_t stack_va;
    uint32_t elf_page_count;
#ifdef LARATIVA_ROOM_ISOLATION_TEST
    bool room_reuse_a;
#endif
    larativa_process_page_t elf_pages[LARATIVA_PROCESS_MAX_ELF_PAGES];
} larativa_process_record_t;

static larativa_process_record_t g_process_records[LARATIVA_MAX_PROCESS_RECORDS];
static uint64_t g_process_reaped_count;

static uint32_t pending_process_identity(const larativa_process_record_t *record) {
    if (!record || record < g_process_records ||
        record >= g_process_records + LARATIVA_MAX_PROCESS_RECORDS)
        return 0x80000000u;
    return 0x80000000u | (uint32_t)(record - g_process_records + 1u);
}

static void zero_bytes(void *ptr, uint64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)ptr;
    for (uint64_t i = 0; i < length; ++i) bytes[i] = 0;
}

static void copy_bytes(void *dst, const void *src, uint64_t length) {
    uint8_t *out = (uint8_t *)dst;
    const uint8_t *in = (const uint8_t *)src;
    for (uint64_t i = 0; i < length; ++i) out[i] = in[i];
}

static larativa_process_record_t *reserve_record(void) {
    for (uint32_t i = 0; i < LARATIVA_MAX_PROCESS_RECORDS; ++i) {
        if (!g_process_records[i].used) {
            zero_bytes(&g_process_records[i], sizeof(g_process_records[i]));
            g_process_records[i].used = true;
            g_process_records[i].task_id = UINT32_MAX;
            return &g_process_records[i];
        }
    }
    return NULL;
}

/* Cleanup is retryable: each ownership flag is cleared only after that step succeeds. */
static bool release_record_resources(larativa_process_record_t *record) {
    if (!record) return false;
    for (uint32_t i = 0; i < record->elf_page_count; ++i) {
        larativa_process_page_t *page = &record->elf_pages[i];
        if (!page->allocated) continue;
        if (page->mapped) {
            uint64_t mapped_phys = 0;
            if (!larativa_vmm_space_unmap_user_page(record->root, page->virtual_address, &mapped_phys) ||
                mapped_phys != page->physical_address) return false;
            page->mapped = false;
        }
    }
    if (record->code_mapped) {
        uint64_t mapped_phys = 0;
        if (!larativa_vmm_space_unmap_user_page(record->root, record->code_va, &mapped_phys) ||
            mapped_phys != record->code_phys) return false;
        record->code_mapped = false;
    }
    if (record->stack_mapped) {
        uint64_t mapped_phys = 0;
        if (!larativa_vmm_space_unmap_user_page(record->root, record->stack_va, &mapped_phys) ||
            mapped_phys != record->stack_phys) return false;
        record->stack_mapped = false;
    }
    if (record->root_created) {
        if (!larativa_vmm_space_destroy(record->root)) return false;
        record->root_created = false;
        record->root = 0;
#ifdef LARATIVA_ROOM_ISOLATION_TEST
        if (record->room_reuse_a) {
            larativa_serial_write("[ROOM-REUSE] A_ROOT_DESTROYED task=");
            larativa_serial_write_u64(record->task_id);
            larativa_serial_write("\n");
        }
#endif
    }
    if (record->code_allocated) {
        if (!larativa_phys_free_pages(record->code_phys, 1u)) return false;
        record->code_allocated = false;
        record->code_phys = 0;
    }
    if (record->stack_allocated) {
        if (!larativa_phys_free_pages(record->stack_phys, 1u)) return false;
        record->stack_allocated = false;
        record->stack_phys = 0;
    }
    for (uint32_t i = 0; i < record->elf_page_count; ++i) {
        larativa_process_page_t *page = &record->elf_pages[i];
        if (page->allocated) {
            if (!larativa_phys_free_pages(page->physical_address, 1u)) return false;
            page->allocated = false;
            page->physical_address = 0;
        }
    }
    record->elf_page_count = 0;
    return true;
}

static void clear_record(larativa_process_record_t *record) {
    if (record) zero_bytes(record, sizeof(*record));
}

static void log_elf_spawn_failure(const char *reason) {
    larativa_serial_write("[ELF-FAIL] ");
    larativa_serial_write(reason ? reason : "unspecified loader failure");
    larativa_serial_write("\n");
}

uint32_t larativa_process_spawn_demo_task(const char *name) {
    if (!larativa_vmm_nx_available()) return UINT32_MAX;
    uint64_t irq_flags = larativa_irq_save();
    larativa_process_record_t *record = reserve_record();
    if (!record) {
        larativa_irq_restore(irq_flags);
        return UINT32_MAX;
    }

    uint64_t code_size = (uint64_t)(larativa_user_demo_end - larativa_user_demo_start);
    if (code_size == 0 || code_size > LARATIVA_PAGE_SIZE) goto fail;

    record->code_phys = larativa_phys_alloc_pages(1u, 1u, "user-process-code", false);
    if (!record->code_phys) goto fail;
    record->code_allocated = true;
    record->stack_phys = larativa_phys_alloc_pages(1u, 1u, "user-process-stack", false);
    if (!record->stack_phys) goto fail;
    record->stack_allocated = true;

    zero_bytes((void *)(uintptr_t)record->code_phys, LARATIVA_PAGE_SIZE);
    zero_bytes((void *)(uintptr_t)record->stack_phys, LARATIVA_PAGE_SIZE);
    copy_bytes((void *)(uintptr_t)record->code_phys, larativa_user_demo_start, code_size);
    /* Microsoft x64 entry ABI: RSP is 8 mod 16 and has a synthetic return slot. */
    *((volatile uint64_t *)(uintptr_t)(record->stack_phys + LARATIVA_PAGE_SIZE - 8u)) = 0;

    if (!larativa_vmm_space_create(pending_process_identity(record), &record->root)) goto fail;
    record->root_created = true;
    uint64_t user_region = larativa_vmm_user_region_base();
    if (!user_region || user_region > UINT64_MAX - USER_STACK_OFFSET - LARATIVA_PAGE_SIZE)
        goto fail;
    record->code_va = user_region + USER_CODE_OFFSET;
    record->stack_va = user_region + USER_STACK_OFFSET;

    if (!larativa_vmm_space_map_user_page(record->root, record->code_va, record->code_phys,
                                          LARATIVA_VM_USER | LARATIVA_VM_EXEC)) goto fail;
    record->code_mapped = true;
    if (!larativa_vmm_space_map_user_page(record->root, record->stack_va, record->stack_phys,
                                          LARATIVA_VM_USER | LARATIVA_VM_WRITE)) goto fail;
    record->stack_mapped = true;

    uint64_t user_stack_top = record->stack_va + LARATIVA_PAGE_SIZE;
    record->task_id = larativa_scheduler_create_user_task(name, record->root,
        record->code_va, record->stack_va, user_stack_top - 8u);
    if (record->task_id == UINT32_MAX) goto fail;
    record->active = true;
    larativa_irq_restore(irq_flags);
    larativa_serial_write("[PROC] Registered reclaimable user process task ");
    larativa_serial_write_u64(record->task_id);
    larativa_serial_write(".\n");
    return record->task_id;

fail:
    if (!release_record_resources(record)) {
        larativa_serial_write("[PROC-FAULT] Spawn rollback incomplete; retaining ownership record for diagnosis.\n");
    } else {
        clear_record(record);
    }
    larativa_irq_restore(irq_flags);
    return UINT32_MAX;
}

static larativa_process_page_t *find_elf_page(larativa_process_record_t *record,
                                               uint64_t virtual_address) {
    if (!record) return NULL;
    uint64_t page_va = virtual_address & ~(LARATIVA_PAGE_SIZE - 1ULL);
    for (uint32_t i = 0; i < record->elf_page_count; ++i) {
        if (record->elf_pages[i].allocated && record->elf_pages[i].virtual_address == page_va)
            return &record->elf_pages[i];
    }
    return NULL;
}

static bool allocate_map_elf_page(larativa_process_record_t *record, uint64_t virtual_address,
                                  uint32_t vm_flags, const char *tag) {
    if (!record || record->elf_page_count >= LARATIVA_PROCESS_MAX_ELF_PAGES ||
        (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0u) return false;
    larativa_process_page_t *page = &record->elf_pages[record->elf_page_count++];
    zero_bytes(page, sizeof(*page));
    page->virtual_address = virtual_address;
    page->physical_address = larativa_phys_alloc_pages(1u, 1u, tag, false);
    if (!page->physical_address) return false;
    page->allocated = true;
    zero_bytes((void *)(uintptr_t)page->physical_address, LARATIVA_PAGE_SIZE);
    if (!larativa_vmm_space_map_user_page(record->root, page->virtual_address,
                                          page->physical_address, vm_flags)) return false;
    page->mapped = true;
    return true;
}

static bool copy_elf_segment_bytes(larativa_process_record_t *record,
                                   const uint8_t *file,
                                   const larativa_elf64_load_segment_t *segment,
                                   uint64_t user_region) {
    if (!record || !file || !segment) return false;
    uint64_t remaining = segment->file_size;
    uint64_t source_offset = segment->file_offset;
    uint64_t destination_va = user_region + segment->virtual_address;
    while (remaining != 0u) {
        larativa_process_page_t *page = find_elf_page(record, destination_va);
        if (!page || !page->allocated || !page->mapped) return false;
        uint64_t in_page = destination_va & (LARATIVA_PAGE_SIZE - 1ULL);
        uint64_t chunk = LARATIVA_PAGE_SIZE - in_page;
        if (chunk > remaining) chunk = remaining;
        copy_bytes((void *)(uintptr_t)(page->physical_address + in_page), file + source_offset, chunk);
        destination_va += chunk;
        source_offset += chunk;
        remaining -= chunk;
    }
    return true;
}

uint32_t larativa_process_spawn_elf(const void *image, uint64_t image_size, const char *name) {
    if (!image || image_size == 0u) {
        log_elf_spawn_failure("invalid image pointer or empty image");
        return UINT32_MAX;
    }
    if (!larativa_vmm_nx_available()) {
        log_elf_spawn_failure("CPU NX support is unavailable");
        return UINT32_MAX;
    }

    uint64_t irq_flags = larativa_irq_save();
    larativa_process_record_t *record = reserve_record();
    if (!record) {
        larativa_irq_restore(irq_flags);
        log_elf_spawn_failure("process ownership table is full");
        return UINT32_MAX;
    }

    const char *failure_reason;
    larativa_elf64_plan_t plan;
    if (!larativa_elf64_parse_static((const uint8_t *)image, image_size,
                                     LARATIVA_ELF64_DEFAULT_USER_SPAN, &plan)) {
        failure_reason = "ELF header or PT_LOAD layout rejected by static parser";
        goto fail;
    }

    /* space_create selects the free PML4 user slot. The user-region base is
       undefined until this succeeds; never query it before creating the root. */
    if (!larativa_vmm_space_create(pending_process_identity(record), &record->root)) {
        failure_reason = "could not create isolated address space or select a free user PML4 slot";
        goto fail;
    }
    record->root_created = true;

    uint64_t user_region = larativa_vmm_user_region_base();
    if (!user_region) {
        failure_reason = "VMM returned no user-region base after address-space creation";
        goto fail;
    }
    if (user_region > UINT64_MAX - LARATIVA_ELF64_DEFAULT_USER_SPAN) {
        failure_reason = "selected user-region base overflows the ELF address span";
        goto fail;
    }

    const uint8_t *file = (const uint8_t *)image;
    for (uint32_t i = 0; i < plan.segment_count; ++i) {
        const larativa_elf64_load_segment_t *segment = &plan.segments[i];
        uint32_t vm_flags = LARATIVA_VM_USER;
        if (segment->flags & LARATIVA_ELF64_PF_W) vm_flags |= LARATIVA_VM_WRITE;
        if (segment->flags & LARATIVA_ELF64_PF_X) vm_flags |= LARATIVA_VM_EXEC;
        for (uint64_t page_offset = segment->page_start;
             page_offset < segment->page_end; page_offset += LARATIVA_PAGE_SIZE) {
            if (page_offset > UINT64_MAX - user_region) {
                failure_reason = "PT_LOAD virtual address overflow after user-region selection";
                goto fail;
            }
            if (!allocate_map_elf_page(record, user_region + page_offset, vm_flags, "elf-load-page")) {
                failure_reason = "could not allocate or map a PT_LOAD page";
                goto fail;
            }
        }
        if (!copy_elf_segment_bytes(record, file, segment, user_region)) {
            failure_reason = "could not copy initialized PT_LOAD bytes into owned pages";
            goto fail;
        }
    }

    const uint64_t stack_top_offset = LARATIVA_ELF64_DEFAULT_USER_SPAN -
                                      (LARATIVA_ELF64_STACK_GUARD_PAGES * LARATIVA_PAGE_SIZE);
    const uint64_t stack_base_offset = stack_top_offset -
                                       (LARATIVA_ELF64_STACK_PAGES * LARATIVA_PAGE_SIZE);
    uint64_t stack_base = user_region + stack_base_offset;
    uint64_t stack_top = user_region + stack_top_offset;
    for (uint32_t i = 0; i < LARATIVA_ELF64_STACK_PAGES; ++i) {
        if (!allocate_map_elf_page(record, stack_base + ((uint64_t)i * LARATIVA_PAGE_SIZE),
                                   LARATIVA_VM_USER | LARATIVA_VM_WRITE, "elf-user-stack")) {
            failure_reason = "could not allocate or map an ELF user-stack page";
            goto fail;
        }
    }

    record->task_id = larativa_scheduler_create_user_task(name ? name : "elf-process", record->root,
        user_region + plan.entry_offset, stack_base, stack_top - 8u);
    if (record->task_id == UINT32_MAX) {
        failure_reason = "scheduler task capacity or guarded kernel-stack allocation exhausted";
        goto fail;
    }
    record->active = true;
    larativa_irq_restore(irq_flags);
    larativa_serial_write("[ELF] Loaded static ELF64 process task ");
    larativa_serial_write_u64(record->task_id);
    larativa_serial_write(" segments="); larativa_serial_write_u64(plan.segment_count);
    larativa_serial_write(" pages="); larativa_serial_write_u64(record->elf_page_count);
    larativa_serial_write(".\n");
    return record->task_id;

fail:
    log_elf_spawn_failure(failure_reason);
    if (!release_record_resources(record)) {
        larativa_serial_write("[ELF-FAULT] ELF load rollback incomplete; retaining ownership record for reaper.\n");
    } else {
        clear_record(record);
    }
    larativa_irq_restore(irq_flags);
    return UINT32_MAX;
}

bool larativa_process_create_demo_tasks(void) {
    if (!larativa_vmm_nx_available()) {
        larativa_serial_write("[PROC] Ring-3 demo disabled: CPU NX support is unavailable.\n");
        return false;
    }
    uint32_t first = larativa_process_spawn_demo_task("user-demo-a");
    if (first == UINT32_MAX) return false;
    uint32_t second = larativa_process_spawn_demo_task("user-demo-b");
    if (second == UINT32_MAX) return false;
    larativa_serial_write("[PROC] Two ring-3 test processes prepared with reclaimable user pages and page tables.\n");
    return true;
}

bool larativa_process_reap_task(uint32_t task_id, uint64_t address_space_root) {
    uint64_t irq_flags = larativa_irq_save();
    for (uint32_t i = 0; i < LARATIVA_MAX_PROCESS_RECORDS; ++i) {
        larativa_process_record_t *record = &g_process_records[i];
        if (!record->used || !record->active || record->task_id != task_id ||
            record->root != address_space_root) continue;
        if (!release_record_resources(record)) {
            larativa_irq_restore(irq_flags);
            return false;
        }
        clear_record(record);
        ++g_process_reaped_count;
        larativa_irq_restore(irq_flags);
        return true;
    }
    /* A user task without an ownership record must never be silently reclaimed. */
    larativa_irq_restore(irq_flags);
    return false;
}

void larativa_process_reap_orphaned(void) {
    uint64_t irq_flags = larativa_irq_save();
    for (uint32_t i = 0; i < LARATIVA_MAX_PROCESS_RECORDS; ++i) {
        larativa_process_record_t *record = &g_process_records[i];
        if (!record->used || record->active || record->task_id != UINT32_MAX) continue;
        if (release_record_resources(record)) {
            clear_record(record);
            ++g_process_reaped_count;
            larativa_serial_write("[REAPER] Reclaimed resources from an incomplete process-spawn rollback.\n");
        } else {
            larativa_serial_write("[REAPER] Incomplete process-spawn rollback still owns resources; retry scheduled.\n");
        }
    }
    larativa_irq_restore(irq_flags);
}

bool larativa_process_task_active(uint32_t task_id) {
    bool active = false;
    uint64_t irq_flags = larativa_irq_save();
    for (uint32_t i = 0; i < LARATIVA_MAX_PROCESS_RECORDS; ++i) {
        if (g_process_records[i].used && g_process_records[i].active &&
            g_process_records[i].task_id == task_id) { active = true; break; }
    }
    larativa_irq_restore(irq_flags);
    return active;
}

uint64_t larativa_process_reaped_count(void) { return g_process_reaped_count; }

#ifdef LARATIVA_ROOM_ISOLATION_TEST
bool larativa_process_task_get_root(uint32_t task_id, uint64_t *out_root) {
    if (!out_root) return false;
    bool found = false;
    uint64_t flags = larativa_irq_save();
    for (uint32_t i = 0; i < LARATIVA_MAX_PROCESS_RECORDS; ++i) {
        const larativa_process_record_t *record = &g_process_records[i];
        if (record->used && record->active && record->task_id == task_id) {
            *out_root = record->root;
            found = true;
            break;
        }
    }
    larativa_irq_restore(flags);
    return found;
}
bool larativa_process_task_mapping_absent(uint32_t task_id, uint64_t address) {
    uint64_t root = 0;
    if (!larativa_process_task_get_root(task_id, &root)) return false;
    return !larativa_vmm_space_user_range(root, address, 1u, false, false);
}
#endif

#ifdef LARATIVA_ENABLE_PROCESS_REAPER_STRESS
static uint32_t count_used_process_records(void) {
    uint32_t count = 0;
    uint64_t irq_flags = larativa_irq_save();
    for (uint32_t i = 0; i < LARATIVA_MAX_PROCESS_RECORDS; ++i)
        if (g_process_records[i].used) ++count;
    larativa_irq_restore(irq_flags);
    return count;
}

/* All boot-created user tasks precede the stress task in the scheduler table.
   Drain both process ownership records and scheduler task records: neither
   ownership-table emptiness nor a task's DEAD state alone proves that the
   address space, guarded kernel stack, and scheduler slot are fully reclaimed. */
static bool wait_for_boot_process_records_to_drain(uint32_t exclusive_task_id,
                                                   uint32_t *out_initial_records,
                                                   uint32_t *out_initial_tasks) {
    larativa_scheduler_stats_t start_stats, current_stats;
    larativa_scheduler_get_stats(&start_stats);
    uint32_t initial_records = count_used_process_records();
    uint32_t initial_tasks = larativa_scheduler_count_unreaped_boot_tasks_before(exclusive_task_id);
    if (out_initial_records) *out_initial_records = initial_records;
    if (out_initial_tasks) *out_initial_tasks = initial_tasks;

    for (uint32_t yields = 0; yields < LARATIVA_REAPER_BOOT_DRAIN_MAX_YIELDS; ++yields) {
        uint32_t records = count_used_process_records();
        uint32_t tasks = larativa_scheduler_count_unreaped_boot_tasks_before(exclusive_task_id);
        if (records == 0u && tasks == 0u) return true;
        larativa_scheduler_get_stats(&current_stats);
        if ((current_stats.ticks - start_stats.ticks) >= LARATIVA_REAPER_BOOT_DRAIN_MAX_TICKS)
            break;
        larativa_scheduler_yield();
    }
    return count_used_process_records() == 0u &&
           larativa_scheduler_count_unreaped_boot_tasks_before(exclusive_task_id) == 0u;
}

static uint32_t spawn_reaper_stress_child(const char *name) {
#ifdef LARATIVA_PROCESS_REAPER_ELF_STRESS
    return larativa_process_spawn_elf(larativa_elf_reaper_image,
                                      larativa_elf_reaper_image_size, name);
#else
    return larativa_process_spawn_demo_task(name);
#endif
}

void LARATIVA_MS_ABI larativa_process_reaper_stress_task(void *argument) {
    (void)argument;
    uint32_t boot_owned_records = 0;
    uint32_t boot_unreaped_tasks = 0;
    uint32_t task_id_limit = larativa_scheduler_current_task_id();
    if (!wait_for_boot_process_records_to_drain(task_id_limit, &boot_owned_records,
                                                &boot_unreaped_tasks)) {
        larativa_serial_write("[FAIL] Process reaper could not drain boot resources before baseline; records=");
        larativa_serial_write_u64(count_used_process_records());
        larativa_serial_write(" pending_tasks=");
        larativa_serial_write_u64(larativa_scheduler_count_unreaped_boot_tasks_before(task_id_limit));
        larativa_serial_write("\n");
        larativa_scheduler_task_exit();
    }
    larativa_serial_write("[REAPER] Boot process records drained before warm-up; initial_records=");
    larativa_serial_write_u64(boot_owned_records);
    larativa_serial_write(" initial_unreaped_tasks=");
    larativa_serial_write_u64(boot_unreaped_tasks);
    larativa_serial_write("\n");
    larativa_serial_write("[REAPER] Boot scheduler task resources drained; pending_boot_tasks=0; task_id_limit=");
    larativa_serial_write_u64(task_id_limit);
    larativa_serial_write("\n");

    /* Warm the kernel stack arena once; its intermediate kernel page-table pages are retained. */
    uint32_t warmup = spawn_reaper_stress_child("reaper-warmup");
    if (warmup == UINT32_MAX) {
        larativa_serial_write("[FAIL] Process reaper stress warm-up spawn failed.\n");
        larativa_scheduler_task_exit();
    }
    while (larativa_process_task_active(warmup)) larativa_scheduler_yield();

    /* The warm-up has exited and its address space + kernel stack have been
       reaped by the bootstrap context before this task can run again. */
    if (count_used_process_records() != 0u) {
        larativa_serial_write("[FAIL] Process reaper warm-up ownership record remains before baseline.\n");
        larativa_scheduler_task_exit();
    }
    larativa_memory_stats_t baseline;
    larativa_phys_get_stats(&baseline);
    larativa_serial_write("[REAPER] Baseline captured after boot drain and warm-up reap; free_bytes=");
    larativa_serial_write_u64(baseline.free_bytes);
    larativa_serial_write("\n");
    for (uint32_t cycle = 0; cycle < LARATIVA_REAPER_STRESS_CYCLES; ++cycle) {
        uint32_t child = spawn_reaper_stress_child("reaper-stress");
        if (child == UINT32_MAX) {
            larativa_serial_write("[FAIL] Process reaper stress spawn failed at cycle ");
            larativa_serial_write_u64(cycle);
            larativa_serial_write(".\n");
            larativa_scheduler_task_exit();
        }
        while (larativa_process_task_active(child)) larativa_scheduler_yield();

        larativa_memory_stats_t current;
        larativa_phys_get_stats(&current);
        if (current.free_bytes != baseline.free_bytes) {
            larativa_serial_write("[FAIL] Process reaper memory drift at cycle ");
            larativa_serial_write_u64(cycle + 1u);
            larativa_serial_write(" baseline_free="); larativa_serial_write_u64(baseline.free_bytes);
            larativa_serial_write(" current_free="); larativa_serial_write_u64(current.free_bytes);
            larativa_serial_write("\n");
            larativa_scheduler_task_exit();
        }
    }
#ifdef LARATIVA_PROCESS_REAPER_ELF_STRESS
    larativa_serial_write("[PASS] ELF process reaper: 1000 create/exit cycles; free physical bytes returned to baseline.\n");
#else
    larativa_serial_write("[PASS] Process reaper: 1000 create/exit cycles; free physical bytes returned to baseline.\n");
#endif
    larativa_scheduler_task_exit();
}
#endif


#if defined(LARATIVA_MEMORY_BOUNDARY_TEST) || defined(LARATIVA_ROOM_ISOLATION_TEST)
uint32_t larativa_process_spawn_memory_test_image(const uint8_t *image,
                                                   uint64_t image_size,
                                                   const char *name,
                                                   uint64_t patch_offset,
                                                   uint64_t patch_value,
                                                   uint64_t private_page_offset) {
    if (!image || image_size == 0u || image_size > LARATIVA_PAGE_SIZE ||
        !larativa_vmm_nx_available()) return UINT32_MAX;
    uint64_t irq_flags = larativa_irq_save();
    larativa_process_record_t *record = reserve_record();
    if (!record) {
        larativa_irq_restore(irq_flags);
        return UINT32_MAX;
    }
    if (patch_offset != UINT64_MAX &&
        (patch_offset > image_size || sizeof(uint64_t) > image_size - patch_offset))
        goto boundary_fail;

    record->code_phys = larativa_phys_alloc_pages(1u, 1u, "memory-boundary-test-code", false);
    if (!record->code_phys) goto boundary_fail;
    record->code_allocated = true;
    record->stack_phys = larativa_phys_alloc_pages(1u, 1u, "memory-boundary-test-stack", false);
    if (!record->stack_phys) goto boundary_fail;
    record->stack_allocated = true;
    zero_bytes((void *)(uintptr_t)record->code_phys, LARATIVA_PAGE_SIZE);
    zero_bytes((void *)(uintptr_t)record->stack_phys, LARATIVA_PAGE_SIZE);
    copy_bytes((void *)(uintptr_t)record->code_phys, image, image_size);

    if (!larativa_vmm_space_create(pending_process_identity(record), &record->root))
        goto boundary_fail;
    record->root_created = true;
    uint64_t user_region = larativa_vmm_user_region_base();
    if (!user_region || user_region > UINT64_MAX - (1ULL << 39)) goto boundary_fail;

    record->code_va = user_region;
    record->stack_va = user_region + USER_STACK_OFFSET;
    if (patch_offset != UINT64_MAX) {
        uint64_t value = patch_value;
        if (patch_value == UINT64_MAX) value = user_region;
        else if (patch_value == UINT64_MAX - 1u) {
            uint64_t target_offset = private_page_offset ? private_page_offset : 0x20000ULL;
            if (user_region > UINT64_MAX - target_offset) goto boundary_fail;
            value = user_region + target_offset;
        }
        *((volatile uint64_t *)(uintptr_t)(record->code_phys + patch_offset)) = value;
    }

    if (!larativa_vmm_space_map_user_page(record->root, record->code_va, record->code_phys,
                                          LARATIVA_VM_USER | LARATIVA_VM_EXEC)) goto boundary_fail;
    record->code_mapped = true;
    if (!larativa_vmm_space_map_user_page(record->root, record->stack_va, record->stack_phys,
                                          LARATIVA_VM_USER | LARATIVA_VM_WRITE)) goto boundary_fail;
    record->stack_mapped = true;

    if (private_page_offset != 0u) {
        if ((private_page_offset & (LARATIVA_PAGE_SIZE - 1u)) != 0u ||
            private_page_offset < 0x20000u ||
            private_page_offset > (1ULL << 39) - LARATIVA_PAGE_SIZE ||
            record->elf_page_count >= LARATIVA_PROCESS_MAX_ELF_PAGES)
            goto boundary_fail;
        larativa_process_page_t *page = &record->elf_pages[record->elf_page_count++];
        page->virtual_address = user_region + private_page_offset;
        page->physical_address = larativa_phys_alloc_pages(1u, 1u, "memory-boundary-test-private", false);
        if (!page->physical_address) goto boundary_fail;
        page->allocated = true;
        zero_bytes((void *)(uintptr_t)page->physical_address, LARATIVA_PAGE_SIZE);
        if (!larativa_vmm_space_map_user_page(record->root, page->virtual_address,
                                              page->physical_address,
                                              LARATIVA_VM_USER | LARATIVA_VM_WRITE))
            goto boundary_fail;
        page->mapped = true;
    }

    uint64_t user_stack_top = record->stack_va + LARATIVA_PAGE_SIZE;
    record->task_id = larativa_scheduler_create_user_task(name ? name : "memory-boundary",
        record->root, record->code_va, record->stack_va, user_stack_top - 8u);
    if (record->task_id == UINT32_MAX) goto boundary_fail;
    record->active = true;
    larativa_irq_restore(irq_flags);
    larativa_serial_write("[SECURITY-TEST] Spawned fixture ");
    larativa_serial_write(name ? name : "memory-boundary");
    larativa_serial_write(" task=");
    larativa_serial_write_u64(record->task_id);
    larativa_serial_write("\n");
    return record->task_id;

boundary_fail:
    if (!release_record_resources(record))
        larativa_serial_write("[SECURITY] decision=DENY task=4294967295 violation=TEST_FIXTURE_ROLLBACK address=0 detail=0 action=RETAIN_FOR_REAPER\n");
    else clear_record(record);
    larativa_irq_restore(irq_flags);
    return UINT32_MAX;
}

#ifdef LARATIVA_ROOM_ISOLATION_TEST
#define LARATIVA_ROOM_REUSE_FRAME_COUNT 3u
#define LARATIVA_ROOM_REUSE_FIRST_OFFSET 0x20000ULL

static void log_room_reuse_frame(const char *owner, uint32_t index, uint64_t physical) {
    larativa_serial_write("[ROOM-REUSE] ");
    larativa_serial_write(owner);
    larativa_serial_write("_FRAME index=");
    larativa_serial_write_u64(index);
    larativa_serial_write(" physical=");
    larativa_serial_write_hex64(physical);
    larativa_serial_write("\n");
}

/* Acceptance-only loader: test frames are deliberately not zeroed on allocation.
   A pages are scrubbed by the physical free path and quarantined until B claims
   those exact frames. B receives no physical address in its user-mode image. */
uint32_t larativa_process_spawn_room_reuse_scrub_image(
    const uint8_t *image, uint64_t image_size, const char *name, bool reuse,
    const uint64_t *reuse_frames, uint64_t *out_frames) {
    if (!image || image_size == 0u || image_size > LARATIVA_PAGE_SIZE ||
        !larativa_vmm_nx_available() || !out_frames ||
        (reuse && !reuse_frames)) return UINT32_MAX;

    uint64_t irq_flags = larativa_irq_save();
    larativa_process_record_t *record = reserve_record();
    if (!record) {
        larativa_irq_restore(irq_flags);
        return UINT32_MAX;
    }
    record->room_reuse_a = !reuse;

    record->code_phys = larativa_phys_alloc_pages(1u, 1u, "room-reuse-test-code", false);
    if (!record->code_phys) goto reuse_fail;
    record->code_allocated = true;
    record->stack_phys = larativa_phys_alloc_pages(1u, 1u, "room-reuse-test-stack", false);
    if (!record->stack_phys) goto reuse_fail;
    record->stack_allocated = true;
    zero_bytes((void *)(uintptr_t)record->code_phys, LARATIVA_PAGE_SIZE);
    zero_bytes((void *)(uintptr_t)record->stack_phys, LARATIVA_PAGE_SIZE);
    copy_bytes((void *)(uintptr_t)record->code_phys, image, image_size);

    if (!larativa_vmm_space_create(pending_process_identity(record), &record->root))
        goto reuse_fail;
    record->root_created = true;
    uint64_t user_region = larativa_vmm_user_region_base();
    if (!user_region || user_region > UINT64_MAX - LARATIVA_ROOM_REUSE_FIRST_OFFSET -
        ((LARATIVA_ROOM_REUSE_FRAME_COUNT - 1u) * LARATIVA_PAGE_SIZE)) goto reuse_fail;

    record->code_va = user_region;
    record->stack_va = user_region + USER_STACK_OFFSET;
    if (!larativa_vmm_space_map_user_page(record->root, record->code_va, record->code_phys,
                                          LARATIVA_VM_USER | LARATIVA_VM_EXEC)) goto reuse_fail;
    record->code_mapped = true;
    if (!larativa_vmm_space_map_user_page(record->root, record->stack_va, record->stack_phys,
                                          LARATIVA_VM_USER | LARATIVA_VM_WRITE)) goto reuse_fail;
    record->stack_mapped = true;

    for (uint32_t i = 0; i < LARATIVA_ROOM_REUSE_FRAME_COUNT; ++i) {
        if (record->elf_page_count >= LARATIVA_PROCESS_MAX_ELF_PAGES) goto reuse_fail;
        larativa_process_page_t *page = &record->elf_pages[record->elf_page_count];
        zero_bytes(page, sizeof(*page));
        page->virtual_address = user_region + LARATIVA_ROOM_REUSE_FIRST_OFFSET +
                                ((uint64_t)i * LARATIVA_PAGE_SIZE);
        if (reuse) {
            if (reuse_frames[i] == 0 ||
                !larativa_phys_claim_scrubbed_test_page(reuse_frames[i])) goto reuse_fail;
            page->physical_address = reuse_frames[i];
        } else {
            page->physical_address = larativa_phys_alloc_pages(1u, 1u, "room-reuse-A", false);
        }
        if (!page->physical_address) goto reuse_fail;
        page->allocated = true;
        ++record->elf_page_count;
        out_frames[i] = page->physical_address;
        if (!larativa_vmm_space_map_user_page(record->root, page->virtual_address,
                                              page->physical_address,
                                              LARATIVA_VM_USER | LARATIVA_VM_WRITE)) goto reuse_fail;
        page->mapped = true;
        log_room_reuse_frame(reuse ? "B" : "A", i, page->physical_address);
    }

    uint64_t user_stack_top = record->stack_va + LARATIVA_PAGE_SIZE;
    record->task_id = larativa_scheduler_create_user_task(
        name ? name : (reuse ? "room-reuse-room-b" : "room-reuse-room-a"),
        record->root, record->code_va, record->stack_va, user_stack_top - 8u);
    if (record->task_id == UINT32_MAX) goto reuse_fail;
    record->active = true;
    larativa_serial_write(reuse ? "[ROOM-REUSE] B_MAPPING_COMPLETE task=" :
                                  "[ROOM-REUSE] A_MAPPING_COMPLETE task=");
    larativa_serial_write_u64(record->task_id);
    larativa_serial_write("\n");
    larativa_irq_restore(irq_flags);
    return record->task_id;

reuse_fail:
    if (!release_record_resources(record)) {
        larativa_serial_write("[PROC-FAULT] Room-reuse fixture rollback incomplete; retaining ownership record.\n");
    } else {
        clear_record(record);
    }
    larativa_irq_restore(irq_flags);
    return UINT32_MAX;
}
#endif

#endif
