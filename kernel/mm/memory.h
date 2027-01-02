#ifndef LARATIVA_MEMORY_H
#define LARATIVA_MEMORY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LARATIVA_PAGE_SIZE 4096ULL
#define LARATIVA_PAGE_SHIFT 12u
#define LARATIVA_MEMORY_MAX_PHYS_BYTES (64ULL * 1024ULL * 1024ULL * 1024ULL)
#define LARATIVA_MEMORY_MAX_ALLOCS 2048u

typedef struct {
    uint64_t total_bytes;
    uint64_t conventional_bytes;
    uint64_t reserved_bytes;
    uint64_t free_bytes;
    uint64_t allocated_bytes;
    uint64_t peak_allocated_bytes;
    uint64_t allocation_count;
    uint64_t free_count;
    uint64_t failed_allocations;
    uint64_t highest_address;
    uint64_t max_managed_address;
    uint64_t descriptor_count;
    uint64_t active_records;
    uint64_t transient_records;
    uint64_t persistent_records;
} larativa_memory_stats_t;

typedef enum {
    LARATIVA_VM_WRITE = 1u << 0,
    LARATIVA_VM_USER  = 1u << 1,
    LARATIVA_VM_EXEC  = 1u << 2,
    LARATIVA_VM_PWT   = 1u << 3,
    LARATIVA_VM_PCD   = 1u << 4
} larativa_vm_flags_t;

typedef struct {
    uint64_t guard_low;
    uint64_t stack_base;
    uint64_t stack_top;
    uint64_t guard_high;
    uint64_t physical_base;
    uint64_t page_count;
    bool active;
    bool mapped;
} larativa_guarded_stack_t;

#define LARATIVA_STACK_OWNER_NAME_MAX 24u
#define LARATIVA_STACK_ALLOCATION_TAG_MAX 32u
#define LARATIVA_STACK_OWNER_ID_NONE UINT32_MAX

typedef enum {
    LARATIVA_STACK_KIND_GENERIC = 0,
    LARATIVA_STACK_KIND_TASK_KERNEL = 1,
    LARATIVA_STACK_KIND_IST_DOUBLE_FAULT = 2,
    LARATIVA_STACK_KIND_IST_PAGE_FAULT = 3
} larativa_stack_kind_t;

/* Immutable-by-copy registry result; safe for read-only interrupt-time lookup. */
typedef struct {
    uint64_t guard_low;
    uint64_t stack_base;
    uint64_t stack_top;
    uint64_t guard_high;
    uint64_t physical_base;
    uint64_t page_count;
    larativa_stack_kind_t kind;
    uint32_t owner_task_id;
    char owner_name[LARATIVA_STACK_OWNER_NAME_MAX];
    char allocation_tag[LARATIVA_STACK_ALLOCATION_TAG_MAX];
    bool low_guard_hit;
    bool high_guard_hit;
} larativa_guarded_stack_info_t;

bool larativa_phys_init(void *memory_map, uint64_t map_size,
                        uint64_t descriptor_size, uint32_t descriptor_version);
uint64_t larativa_phys_alloc_pages(uint64_t page_count, uint64_t alignment_pages,
                                   const char *tag, bool persistent);
bool larativa_phys_free_pages(uint64_t physical_base, uint64_t page_count);
#ifdef LARATIVA_ROOM_ISOLATION_TEST
bool larativa_phys_claim_scrubbed_test_page(uint64_t physical_base);
#endif
void larativa_phys_get_stats(larativa_memory_stats_t *out_stats);
void larativa_phys_dump_stats(void);
void larativa_phys_report_leaks(void);

typedef enum {
    LARATIVA_SECURITY_INHERITED_USER_MAPPING = 1,
    LARATIVA_SECURITY_INHERITED_PAGE_TABLE_INVALID = 2,
    LARATIVA_SECURITY_KERNEL_USER_MAPPING_REQUEST = 3,
    LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED = 4,
    LARATIVA_SECURITY_USER_PAGE_FAULT = 5,
    LARATIVA_SECURITY_USER_GENERAL_PROTECTION = 6,
    LARATIVA_SECURITY_USER_SYSCALL_POINTER = 7,
    LARATIVA_SECURITY_USER_EXCEPTION = 8,
    LARATIVA_SECURITY_EVENT_COUNT = 9
} larativa_security_event_id_t;

void larativa_security_log_event(uint32_t task_id, uint32_t violation,
                                 uint64_t address, uint64_t detail,
                                 const char *action);
uint64_t larativa_security_event_count(uint32_t violation);

bool larativa_vmm_init(void);
bool larativa_vmm_enable_write_protect(void);
bool larativa_vmm_map_page(uint64_t virtual_address, uint64_t physical_address,
                           uint32_t flags);
bool larativa_vmm_unmap_page(uint64_t virtual_address);
bool larativa_vmm_protect_page(uint64_t virtual_address, uint32_t flags);
bool larativa_vmm_map_range(uint64_t virtual_address, uint64_t physical_address,
                            uint64_t page_count, uint32_t flags);
bool larativa_vmm_unmap_range(uint64_t virtual_address, uint64_t page_count);
bool larativa_vmm_protect_range(uint64_t virtual_address, uint64_t page_count,
                                uint32_t flags);
bool larativa_vmm_translate(uint64_t virtual_address, uint64_t *physical_address,
                            uint64_t *effective_flags);
uint64_t larativa_vmm_current_root(void);
bool larativa_vmm_space_create(uint32_t requester_task_id, uint64_t *out_root);
/* Base of the dynamically selected canonical lower-half user PML4 region. */
uint64_t larativa_vmm_user_region_base(void);
bool larativa_vmm_space_map_user_page(uint64_t root, uint64_t virtual_address,
                                      uint64_t physical_address, uint32_t flags);
bool larativa_vmm_space_protect_user_page(uint64_t root, uint64_t virtual_address,
                                          uint32_t flags);
bool larativa_vmm_space_unmap_user_page(uint64_t root, uint64_t virtual_address,
                                        uint64_t *out_physical_address);
bool larativa_vmm_space_destroy(uint64_t root);
bool larativa_vmm_space_translate(uint64_t root, uint64_t virtual_address,
                                  uint64_t *physical_address, uint64_t *effective_flags);
bool larativa_vmm_space_user_range(uint64_t root, uint64_t address, uint64_t length,
                                   bool require_write, bool require_execute);
bool larativa_vmm_activate_root(uint64_t root);
bool larativa_vmm_root_is_valid(uint64_t root);
bool larativa_vmm_nx_available(void);
bool larativa_memory_protect_kernel_image(void *image_base, uint64_t image_size);

bool larativa_guarded_stack_create(uint64_t page_count, larativa_guarded_stack_t *out_stack);
bool larativa_guarded_stack_create_tagged(uint64_t page_count, const char *allocation_tag,
                                          bool persistent, larativa_guarded_stack_t *out_stack);
bool larativa_guarded_stack_create_owned(uint64_t page_count, const char *allocation_tag,
                                         larativa_stack_kind_t kind, uint32_t owner_task_id,
                                         const char *owner_name, bool persistent,
                                         larativa_guarded_stack_t *out_stack);
bool larativa_guarded_stack_lookup_guard(uint64_t fault_address,
                                         larativa_guarded_stack_info_t *out_info);
bool larativa_guarded_stack_destroy(larativa_guarded_stack_t *stack);
bool larativa_guarded_stack_verify(const larativa_guarded_stack_t *stack);
bool larativa_guarded_stack_is_guard_address(uint64_t fault_address);

#if defined(LARATIVA_GUARDED_STACK_FAULT_TEST) || defined(LARATIVA_IST_FOUNDATION_TEST) || defined(LARATIVA_ACTUAL_STACK_OVERFLOW_TEST)
uint64_t larativa_phys_active_tag_count(const char *tag);
#endif
#ifdef LARATIVA_GUARDED_STACK_FAULT_TEST
bool larativa_guarded_stack_fault_try_recover(uint64_t vector, uint64_t cs,
    uint64_t cr2, uint64_t error_code, uint64_t rip, uint64_t *out_recovery_rip);
#endif

bool larativa_memory_self_test(void);
#ifdef LARATIVA_MEMORY_BOUNDARY_TEST
bool larativa_vmm_boundary_self_test(void);
#endif
void larativa_memory_diagnostics_dump(void);

#endif
