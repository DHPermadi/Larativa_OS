#include "memory.h"
#include "user_layout.h"
#include "../include/larativa_kernel.h"
#include "../arch/x86_64/cpu.h"
#include "../sched/scheduler.h"

#define PAGE_PRESENT (1ULL << 0)
#define PAGE_WRITE   (1ULL << 1)
#define PAGE_USER    (1ULL << 2)
#define PAGE_PWT     (1ULL << 3)
#define PAGE_PCD     (1ULL << 4)
#define PAGE_ACCESSED (1ULL << 5)
#define PAGE_DIRTY   (1ULL << 6)
#define PAGE_PS      (1ULL << 7)
#define PAGE_GLOBAL  (1ULL << 8)
#define PAGE_PAT_LARGE (1ULL << 12)
#define PAGE_NX      (1ULL << 63)
#define PAGE_ADDR_MASK 0x000FFFFFFFFFF000ULL
#define PAGE_1G_ADDR_MASK 0x000FFFFFC0000000ULL
#define PAGE_2M_ADDR_MASK 0x000FFFFFFFE00000ULL
#define CR0_WP (1ULL << 16)
#define CR4_LA57 (1ULL << 12)
#define EFER_MSR 0xC0000080u
#define EFER_NXE (1ULL << 11)
#define CPUID_EXT_MAX 0x80000000u
#define CPUID_EXT_FEATURES 0x80000001u
#define CPUID_NX_BIT (1u << 20)

static uint64_t g_current_root;
static uint64_t g_kernel_root;
#define LARATIVA_MAX_USER_SPACES 16u
static uint16_t g_user_pml4_slot = LARATIVA_USER_PML4_SLOT_UNSET;
static uint64_t g_user_space_roots[LARATIVA_MAX_USER_SPACES];
static uint32_t g_user_space_count;
static bool g_nx_available;
static bool g_vmm_ready;
static bool g_write_protect_enabled;
#define LARATIVA_MAX_PAGE_TABLE_PAGES 4096u
static uint64_t g_page_table_pages[LARATIVA_MAX_PAGE_TABLE_PAGES];
static uint32_t g_page_table_page_count;
typedef struct {
    uint64_t physical;
    uint32_t level;
} audit_page_seen_t;
static audit_page_seen_t g_audit_seen_pages[LARATIVA_MAX_PAGE_TABLE_PAGES];
static uint32_t g_audit_seen_count;
static uint64_t g_security_event_counts[LARATIVA_SECURITY_EVENT_COUNT];

static const char *security_violation_name(uint32_t violation) {
    switch (violation) {
        case LARATIVA_SECURITY_INHERITED_USER_MAPPING: return "INHERITED_USER_MAPPING";
        case LARATIVA_SECURITY_INHERITED_PAGE_TABLE_INVALID: return "INHERITED_PAGE_TABLE_INVALID";
        case LARATIVA_SECURITY_KERNEL_USER_MAPPING_REQUEST: return "KERNEL_USER_MAPPING_REQUEST";
        case LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED: return "PROCESS_USER_MAPPING_REJECTED";
        case LARATIVA_SECURITY_USER_PAGE_FAULT: return "RING3_PAGE_FAULT";
        case LARATIVA_SECURITY_USER_GENERAL_PROTECTION: return "RING3_GENERAL_PROTECTION";
        case LARATIVA_SECURITY_USER_SYSCALL_POINTER: return "SYSCALL_WRITE_POINTER";
        case LARATIVA_SECURITY_USER_EXCEPTION: return "RING3_EXCEPTION";
        default: return "UNKNOWN";
    }
}

void larativa_security_log_event(uint32_t task_id, uint32_t violation,
                                uint64_t address, uint64_t detail,
                                const char *action) {
    if (violation < LARATIVA_SECURITY_EVENT_COUNT)
        ++g_security_event_counts[violation];
    larativa_serial_write("[SECURITY] decision=DENY task=");
    larativa_serial_write_u64(task_id);
    larativa_serial_write(" violation=");
    larativa_serial_write(security_violation_name(violation));
    larativa_serial_write(" address=");
    larativa_serial_write_hex64(address);
    larativa_serial_write(" detail=");
    larativa_serial_write_hex64(detail);
    larativa_serial_write(" action=");
    larativa_serial_write(action ? action : "REJECT");
    larativa_serial_write("\n");
}

uint64_t larativa_security_event_count(uint32_t violation) {
    return violation < LARATIVA_SECURITY_EVENT_COUNT ? g_security_event_counts[violation] : 0;
}

static bool vm_flags_valid(uint32_t flags) {
    const uint32_t allowed = LARATIVA_VM_WRITE | LARATIVA_VM_USER | LARATIVA_VM_EXEC |
                             LARATIVA_VM_PWT | LARATIVA_VM_PCD;
    return (flags & ~allowed) == 0;
}

static uint32_t current_security_task_id(void) {
    return larativa_scheduler_current_task_id();
}

static bool is_canonical(uint64_t address) {
    uint64_t upper = address >> 48;
    return ((address >> 47) & 1ULL) ? upper == 0xFFFFULL : upper == 0;
}

static void zero_page(uint64_t physical_address) {
    volatile uint64_t *words = (volatile uint64_t *)(uintptr_t)physical_address;
    for (uint32_t i = 0; i < (LARATIVA_PAGE_SIZE / sizeof(uint64_t)); ++i) words[i] = 0;
}

static uint64_t *table_pointer(uint64_t entry) {
    return (uint64_t *)(uintptr_t)(entry & PAGE_ADDR_MASK);
}

static uint64_t allocate_table_page(void) {
    uint64_t page = larativa_phys_alloc_pages(1, 1, "page-table", true);
    if (page) zero_page(page);
    return page;
}

static void flush_all_translations(void) {
    if (g_current_root) larativa_write_cr3(g_current_root);
}

static bool split_1g_page(uint64_t *entry) {
    uint64_t old = *entry;
    if (!(old & PAGE_PRESENT) || !(old & PAGE_PS)) return false;
    uint64_t new_pd_phys = allocate_table_page();
    if (!new_pd_phys) return false;
    uint64_t *new_pd = (uint64_t *)(uintptr_t)new_pd_phys;
    uint64_t base = old & PAGE_1G_ADDR_MASK;
    uint64_t common = old & (PAGE_PRESENT | PAGE_WRITE | PAGE_USER | PAGE_PWT |
                             PAGE_PCD | PAGE_ACCESSED | PAGE_DIRTY | PAGE_GLOBAL | PAGE_NX);
    uint64_t pat = old & PAGE_PAT_LARGE;
    for (uint64_t i = 0; i < 512; ++i) {
        new_pd[i] = (base + (i * 0x200000ULL)) | common | PAGE_PS | pat;
    }
    uint64_t parent_flags = PAGE_PRESENT | PAGE_WRITE;
    if (old & PAGE_USER) parent_flags |= PAGE_USER;
    if (old & PAGE_NX) parent_flags |= PAGE_NX;
    *entry = new_pd_phys | parent_flags;
    flush_all_translations();
    return true;
}

static bool split_2m_page(uint64_t *entry) {
    uint64_t old = *entry;
    if (!(old & PAGE_PRESENT) || !(old & PAGE_PS)) return false;
    uint64_t new_pt_phys = allocate_table_page();
    if (!new_pt_phys) return false;
    uint64_t *new_pt = (uint64_t *)(uintptr_t)new_pt_phys;
    uint64_t base = old & PAGE_2M_ADDR_MASK;
    uint64_t common = old & (PAGE_PRESENT | PAGE_WRITE | PAGE_USER | PAGE_PWT |
                             PAGE_PCD | PAGE_ACCESSED | PAGE_DIRTY | PAGE_GLOBAL | PAGE_NX);
    bool pat = (old & PAGE_PAT_LARGE) != 0;
    for (uint64_t i = 0; i < 512; ++i) {
        new_pt[i] = (base + (i * LARATIVA_PAGE_SIZE)) | common | (pat ? PAGE_PS : 0);
    }
    uint64_t parent_flags = PAGE_PRESENT | PAGE_WRITE;
    if (old & PAGE_USER) parent_flags |= PAGE_USER;
    if (old & PAGE_NX) parent_flags |= PAGE_NX;
    *entry = new_pt_phys | parent_flags;
    flush_all_translations();
    return true;
}

static bool ensure_table(uint64_t *parent_entry, bool user, bool executable, uint64_t **out_table) {
    if (!(*parent_entry & PAGE_PRESENT)) {
        uint64_t new_table = allocate_table_page();
        if (!new_table) return false;
        *parent_entry = new_table | PAGE_PRESENT | PAGE_WRITE | (user ? PAGE_USER : 0);
    } else {
        /*
         * UEFI may keep its active page-table pages read-only in the current
         * address space.  Do not write an entry when its effective flags are
         * already suitable: a redundant read-modify-write can fault once
         * CR0.WP is enabled, even when the value would remain unchanged.
         */
        uint64_t current = *parent_entry;
        uint64_t updated = current | PAGE_WRITE;
        if (user) updated |= PAGE_USER;
        if (executable) updated &= ~PAGE_NX;
        if (updated != current) *parent_entry = updated;
    }
    *out_table = table_pointer(*parent_entry);
    return true;
}

static bool get_leaf_entry(uint64_t virtual_address, bool create, bool user, bool executable,
                           uint64_t **out_leaf) {
    if (!is_canonical(virtual_address) || !g_vmm_ready) return false;
    uint64_t *pml4 = (uint64_t *)(uintptr_t)g_current_root;
    uint16_t i4 = (uint16_t)((virtual_address >> 39) & 0x1FFu);
    uint16_t i3 = (uint16_t)((virtual_address >> 30) & 0x1FFu);
    uint16_t i2 = (uint16_t)((virtual_address >> 21) & 0x1FFu);
    uint16_t i1 = (uint16_t)((virtual_address >> 12) & 0x1FFu);
    uint64_t *pdpt, *pd, *pt;

    if (create) {
        if (!ensure_table(&pml4[i4], user, executable, &pdpt)) return false;
    } else {
        if (!(pml4[i4] & PAGE_PRESENT)) return false;
        pdpt = table_pointer(pml4[i4]);
    }

    if ((pdpt[i3] & PAGE_PRESENT) && (pdpt[i3] & PAGE_PS)) {
        if (!create || !split_1g_page(&pdpt[i3])) return false;
    }
    if (create) {
        if (!ensure_table(&pdpt[i3], user, executable, &pd)) return false;
    } else {
        if (!(pdpt[i3] & PAGE_PRESENT)) return false;
        pd = table_pointer(pdpt[i3]);
    }

    if ((pd[i2] & PAGE_PRESENT) && (pd[i2] & PAGE_PS)) {
        if (!create || !split_2m_page(&pd[i2])) return false;
    }
    if (create) {
        if (!ensure_table(&pd[i2], user, executable, &pt)) return false;
    } else {
        if (!(pd[i2] & PAGE_PRESENT)) return false;
        pt = table_pointer(pd[i2]);
    }
    *out_leaf = &pt[i1];
    return true;
}

static uint64_t flags_to_pte(uint32_t flags) {
    uint64_t result = PAGE_PRESENT;
    if (flags & LARATIVA_VM_WRITE) result |= PAGE_WRITE;
    if (flags & LARATIVA_VM_USER) result |= PAGE_USER;
    if (flags & LARATIVA_VM_PWT) result |= PAGE_PWT;
    if (flags & LARATIVA_VM_PCD) result |= PAGE_PCD;
    if (!(flags & LARATIVA_VM_EXEC)) {
        if (g_nx_available) result |= PAGE_NX;
    }
    return result;
}

bool larativa_vmm_init(void) {
    /* UEFI may hand off with CR0.WP already set. Merely deferring our own
       enable is not sufficient: the bit is inherited CPU state. Temporarily
       clear it before PE/page-table edits, then re-enable it only after the
       kernel has made its writable regions and paging structures writable. */
    uint64_t firmware_cr0 = larativa_read_cr0();
    larativa_serial_write("[MMU] Firmware CR0 at handoff: 0x");
    larativa_serial_write_hex64(firmware_cr0);
    larativa_serial_write("\n");
    if (firmware_cr0 & CR0_WP) {
        larativa_write_cr0(firmware_cr0 & ~CR0_WP);
        larativa_write_cr3(larativa_read_cr3());
        if (larativa_read_cr0() & CR0_WP) {
            larativa_serial_write("[MMU] Could not clear inherited firmware CR0.WP.\n");
            return false;
        }
        larativa_serial_write("[MMU] Inherited firmware CR0.WP cleared for bootstrap page-table edits.\n");
    } else {
        larativa_serial_write("[MMU] Firmware CR0.WP was already clear.\n");
    }

    uint32_t max_leaf = 0, a = 0, b = 0, c = 0, d = 0;
    larativa_cpuid(0x80000000u, 0, &max_leaf, NULL, NULL, NULL);
    if (max_leaf >= CPUID_EXT_FEATURES) {
        larativa_cpuid(CPUID_EXT_FEATURES, 0, &a, &b, &c, &d);
        g_nx_available = (d & CPUID_NX_BIT) != 0;
    } else {
        g_nx_available = false;
    }

    if (larativa_read_cr4() & CR4_LA57) {
        larativa_serial_write("[MMU] Five-level paging (LA57) is not supported by this bootstrap manager.\n");
        return false;
    }

    g_current_root = larativa_read_cr3() & PAGE_ADDR_MASK;
    g_kernel_root = g_current_root;
    g_user_space_count = 0;
    g_user_pml4_slot = LARATIVA_USER_PML4_SLOT_UNSET;
    for (uint32_t i = 0; i < LARATIVA_MAX_USER_SPACES; ++i) g_user_space_roots[i] = 0;
    if (!g_current_root || (g_current_root & (LARATIVA_PAGE_SIZE - 1ULL))) {
        larativa_serial_write("[MMU] Invalid current CR3 root.\n");
        return false;
    }

    if (g_nx_available) {
        uint64_t efer = larativa_rdmsr(EFER_MSR);
        if (!(efer & EFER_NXE)) larativa_wrmsr(EFER_MSR, efer | EFER_NXE);
    }

    /* CR0.WP is now known clear. It is re-enabled only after PE .data/.bss
       and all active paging-structure identity mappings are writable. */
    g_write_protect_enabled = false;
    g_vmm_ready = true;

    larativa_serial_write("[MMU] Current page-table root: 0x");
    larativa_serial_write_hex64(g_current_root);
    larativa_serial_write("\n[MMU] NX support: ");
    larativa_serial_write(g_nx_available ? "enabled\n" : "not available\n");
    larativa_serial_write("[MMU] Supervisor write-protect (CR0.WP): deferred until memory hardening\n");
    return true;
}

static bool add_page_table_page(uint64_t physical_address) {
    for (uint32_t i = 0; i < g_page_table_page_count; ++i) {
        if (g_page_table_pages[i] == physical_address) return true;
    }
    if (g_page_table_page_count >= LARATIVA_MAX_PAGE_TABLE_PAGES) return false;
    g_page_table_pages[g_page_table_page_count++] = physical_address;
    return true;
}

/* Collect every reachable PML4/PDPT/PD/PT page. This kernel dereferences
   paging structures through their identity-mapped physical addresses. */
static bool collect_page_table_tree(uint64_t table_physical, uint32_t level) {
    if (level == 0 || !table_physical ||
        (table_physical & (LARATIVA_PAGE_SIZE - 1ULL)) != 0) return false;
    for (uint32_t seen = 0; seen < g_page_table_page_count; ++seen) {
        if (g_page_table_pages[seen] == table_physical) return true;
    }
    if (!add_page_table_page(table_physical)) return false;

    volatile uint64_t *table = (volatile uint64_t *)(uintptr_t)table_physical;
    if (level == 1) return true;

    for (uint32_t i = 0; i < 512u; ++i) {
        uint64_t entry = table[i];
        if (!(entry & PAGE_PRESENT) || (entry & PAGE_PS)) continue;
        uint64_t child = entry & PAGE_ADDR_MASK;
        if (!child || !collect_page_table_tree(child, level - 1u)) return false;
    }
    return true;
}

bool larativa_vmm_enable_write_protect(void) {
    if (!g_vmm_ready) return false;
    if (g_write_protect_enabled) return true;

    larativa_serial_write("[MMU] Preparing writable identity mappings for page-table memory...\n");
    g_page_table_page_count = 0;
    uint32_t processed = 0;
    bool stable = false;

    /* Protecting a table page can split a huge identity mapping and add new
       paging structures. Rescan until no new table pages appear. */
    for (uint32_t round = 0; round < 8u; ++round) {
        if (!collect_page_table_tree(g_current_root, 4u)) {
            larativa_serial_write("[MMU] Page-table walk exceeded its safety bound.\n");
            return false;
        }
        while (processed < g_page_table_page_count) {
            uint64_t page = g_page_table_pages[processed++];
            if (!larativa_vmm_protect_page(page, LARATIVA_VM_WRITE)) {
                larativa_serial_write("[MMU] Could not make page-table page writable: 0x");
                larativa_serial_write_hex64(page);
                larativa_serial_write("\n");
                return false;
            }
        }
        uint32_t before_rescan = g_page_table_page_count;
        if (!collect_page_table_tree(g_current_root, 4u)) return false;
        if (g_page_table_page_count == before_rescan && processed == g_page_table_page_count) {
            stable = true;
            break;
        }
    }
    if (!stable) {
        larativa_serial_write("[MMU] Page-table mappings did not stabilize.\n");
        return false;
    }

    larativa_serial_write("[MMU] Writable page-table pages: ");
    larativa_serial_write_u64(g_page_table_page_count);
    larativa_serial_write("\n");

    uint64_t cr0 = larativa_read_cr0();
    if (!(cr0 & CR0_WP)) larativa_write_cr0(cr0 | CR0_WP);
    flush_all_translations();
    g_write_protect_enabled = true;
    larativa_serial_write("[PASS] Supervisor write-protect (CR0.WP) enabled after memory hardening.\n");
    return true;
}

static bool map_page_internal(uint64_t virtual_address, uint64_t physical_address,
                               uint32_t flags, bool process_user_mapping) {
    uint32_t task_id = current_security_task_id();
    if (!vm_flags_valid(flags) ||
        (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (physical_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (physical_address & ~PAGE_ADDR_MASK) != 0 ||
        !is_canonical(virtual_address)) {
        if (flags & LARATIVA_VM_USER)
            larativa_security_log_event(task_id,
                process_user_mapping ? LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED
                                     : LARATIVA_SECURITY_KERNEL_USER_MAPPING_REQUEST,
                virtual_address, flags, "REJECT_INVALID_MAPPING_ARGUMENTS");
        return false;
    }

    bool user = (flags & LARATIVA_VM_USER) != 0;
    uint16_t pml4_slot = (uint16_t)((virtual_address >> 39) & 0x1FFu);
    if (process_user_mapping) {
        if (!user || !larativa_vmm_root_is_valid(g_current_root) ||
            g_current_root == g_kernel_root ||
            g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET ||
            pml4_slot != g_user_pml4_slot || ((virtual_address >> 47) & 1ULL) != 0 ||
            ((flags & LARATIVA_VM_WRITE) && (flags & LARATIVA_VM_EXEC))) {
            larativa_security_log_event(task_id, LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
                                        virtual_address, flags, "REJECT_USER_MAP");
            return false;
        }
    } else {
        if (user || g_current_root != g_kernel_root) {
            larativa_security_log_event(task_id, LARATIVA_SECURITY_KERNEL_USER_MAPPING_REQUEST,
                                        virtual_address, flags,
                                        user ? "REJECT_KERNEL_USER_MAP" : "REJECT_NON_KERNEL_ROOT_MAP");
            return false;
        }
        if (g_user_pml4_slot != LARATIVA_USER_PML4_SLOT_UNSET &&
            pml4_slot == g_user_pml4_slot) {
            larativa_security_log_event(task_id, LARATIVA_SECURITY_KERNEL_USER_MAPPING_REQUEST,
                                        virtual_address, flags, "REJECT_RESERVED_USER_SLOT");
            return false;
        }
    }
    if (!(flags & LARATIVA_VM_EXEC) && !g_nx_available) {
        if (process_user_mapping)
            larativa_security_log_event(task_id, LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
                                        virtual_address, flags, "REJECT_NX_UNAVAILABLE");
        return false;
    }
    uint64_t *pte = NULL;
    if (!get_leaf_entry(virtual_address, true, process_user_mapping,
                        (flags & LARATIVA_VM_EXEC) != 0, &pte) ||
        !pte || (*pte & PAGE_PRESENT)) {
        if (process_user_mapping)
            larativa_security_log_event(task_id, LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
                                        virtual_address, flags, "REJECT_USER_PAGE_TABLE_OR_OCCUPIED");
        return false;
    }
    *pte = physical_address | flags_to_pte(flags);
    larativa_invlpg(virtual_address);
    return true;
}

bool larativa_vmm_map_page(uint64_t virtual_address, uint64_t physical_address,
                           uint32_t flags) {
    return map_page_internal(virtual_address, physical_address, flags, false);
}


bool larativa_vmm_unmap_page(uint64_t virtual_address) {
    if (g_current_root != g_kernel_root ||
        (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        !is_canonical(virtual_address)) {
        larativa_security_log_event(current_security_task_id(),
            LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
            virtual_address, 0, "REJECT_NON_KERNEL_UNMAP");
        return false;
    }
    if (g_user_pml4_slot != LARATIVA_USER_PML4_SLOT_UNSET &&
        ((virtual_address >> 39) & 0x1FFu) == g_user_pml4_slot) {
        larativa_security_log_event(current_security_task_id(),
            LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
            virtual_address, 0, "REJECT_KERNEL_UNMAP_USER_SLOT");
        return false;
    }
    if (!larativa_vmm_translate(virtual_address, NULL, NULL)) return false;
    uint64_t *pte = NULL;
    if (!get_leaf_entry(virtual_address, true, false, false, &pte) ||
        !pte || !(*pte & PAGE_PRESENT)) return false;
    *pte = 0;
    larativa_invlpg(virtual_address);
    return true;
}


bool larativa_vmm_protect_page(uint64_t virtual_address, uint32_t flags) {
    if (g_current_root != g_kernel_root ||
        !vm_flags_valid(flags) || (flags & LARATIVA_VM_USER) != 0 ||
        (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        !is_canonical(virtual_address)) {
        if (flags & LARATIVA_VM_USER)
            larativa_security_log_event(current_security_task_id(),
                LARATIVA_SECURITY_KERNEL_USER_MAPPING_REQUEST,
                virtual_address, flags, "REJECT_KERNEL_PROTECT_USER");
        return false;
    }
    if (g_user_pml4_slot != LARATIVA_USER_PML4_SLOT_UNSET &&
        ((virtual_address >> 39) & 0x1FFu) == g_user_pml4_slot) {
        larativa_security_log_event(current_security_task_id(),
            LARATIVA_SECURITY_KERNEL_USER_MAPPING_REQUEST,
            virtual_address, flags, "REJECT_KERNEL_PROTECT_PRIVATE_SLOT");
        return false;
    }
    if (!(flags & LARATIVA_VM_EXEC) && !g_nx_available) return false;
    if (!larativa_vmm_translate(virtual_address, NULL, NULL)) return false;
    uint64_t *pte = NULL;
    if (!get_leaf_entry(virtual_address, true, false,
                        (flags & LARATIVA_VM_EXEC) != 0, &pte) ||
        !pte || !(*pte & PAGE_PRESENT)) return false;
    uint64_t address = *pte & PAGE_ADDR_MASK;
    uint64_t retained = *pte & (PAGE_PWT | PAGE_PCD | PAGE_ACCESSED | PAGE_DIRTY |
                                PAGE_GLOBAL | (1ULL << 7));
    *pte = address | retained | flags_to_pte(flags);
    larativa_invlpg(virtual_address);
    return true;
}


bool larativa_vmm_map_range(uint64_t virtual_address, uint64_t physical_address,
                            uint64_t page_count, uint32_t flags) {
    if (page_count == 0 || (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (physical_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        page_count > (UINT64_MAX - virtual_address) / LARATIVA_PAGE_SIZE ||
        page_count > (UINT64_MAX - physical_address) / LARATIVA_PAGE_SIZE) return false;
    uint64_t mapped = 0;
    for (; mapped < page_count; ++mapped) {
        if (!larativa_vmm_map_page(virtual_address + mapped * LARATIVA_PAGE_SIZE,
                                   physical_address + mapped * LARATIVA_PAGE_SIZE, flags)) break;
    }
    if (mapped == page_count) return true;
    while (mapped) {
        --mapped;
        (void)larativa_vmm_unmap_page(virtual_address + mapped * LARATIVA_PAGE_SIZE);
    }
    return false;
}

bool larativa_vmm_unmap_range(uint64_t virtual_address, uint64_t page_count) {
    if (page_count == 0 || (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        page_count > (UINT64_MAX - virtual_address) / LARATIVA_PAGE_SIZE) return false;
    for (uint64_t i = 0; i < page_count; ++i) {
        if (!larativa_vmm_unmap_page(virtual_address + i * LARATIVA_PAGE_SIZE)) return false;
    }
    return true;
}

bool larativa_vmm_protect_range(uint64_t virtual_address, uint64_t page_count,
                                uint32_t flags) {
    if (page_count == 0 || (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        page_count > (UINT64_MAX - virtual_address) / LARATIVA_PAGE_SIZE) return false;
    for (uint64_t i = 0; i < page_count; ++i) {
        if (!larativa_vmm_translate(virtual_address + i * LARATIVA_PAGE_SIZE, NULL, NULL))
            return false;
    }
    for (uint64_t i = 0; i < page_count; ++i) {
        if (!larativa_vmm_protect_page(virtual_address + i * LARATIVA_PAGE_SIZE, flags)) return false;
    }
    return true;
}

static uint64_t effective_mapping_flags(const uint64_t *entries, uint32_t count) {
    uint64_t leaf = entries[count - 1u];
    uint64_t result = leaf & ~PAGE_ADDR_MASK & ~(PAGE_WRITE | PAGE_USER | PAGE_NX);
    bool writable = true;
    bool user = true;
    bool nx = false;
    for (uint32_t i = 0; i < count; ++i) {
        if (!(entries[i] & PAGE_WRITE)) writable = false;
        if (!(entries[i] & PAGE_USER)) user = false;
        if (entries[i] & PAGE_NX) nx = true;
    }
    if (writable) result |= PAGE_WRITE;
    if (user) result |= PAGE_USER;
    if (nx) result |= PAGE_NX;
    return result;
}

bool larativa_vmm_translate(uint64_t virtual_address, uint64_t *physical_address,
                            uint64_t *effective_flags) {
    if (!is_canonical(virtual_address) || !g_vmm_ready) return false;
    uint64_t *pml4 = (uint64_t *)(uintptr_t)g_current_root;
    uint64_t e4 = pml4[(virtual_address >> 39) & 0x1FFu];
    if (!(e4 & PAGE_PRESENT)) return false;
    uint64_t *pdpt = table_pointer(e4);
    uint64_t e3 = pdpt[(virtual_address >> 30) & 0x1FFu];
    if (!(e3 & PAGE_PRESENT)) return false;
    if (e3 & PAGE_PS) {
        if (physical_address) *physical_address = (e3 & PAGE_1G_ADDR_MASK) | (virtual_address & 0x3FFFFFFFULL);
        if (effective_flags) {
            uint64_t permissions[] = {e4, e3};
            *effective_flags = effective_mapping_flags(permissions, 2u);
        }
        return true;
    }
    uint64_t *pd = table_pointer(e3);
    uint64_t e2 = pd[(virtual_address >> 21) & 0x1FFu];
    if (!(e2 & PAGE_PRESENT)) return false;
    if (e2 & PAGE_PS) {
        if (physical_address) *physical_address = (e2 & PAGE_2M_ADDR_MASK) | (virtual_address & 0x1FFFFFULL);
        if (effective_flags) {
            uint64_t permissions[] = {e4, e3, e2};
            *effective_flags = effective_mapping_flags(permissions, 3u);
        }
        return true;
    }
    uint64_t *pt = table_pointer(e2);
    uint64_t e1 = pt[(virtual_address >> 12) & 0x1FFu];
    if (!(e1 & PAGE_PRESENT)) return false;
    if (physical_address) *physical_address = (e1 & PAGE_ADDR_MASK) | (virtual_address & 0xFFFULL);
    if (effective_flags) {
        uint64_t permissions[] = {e4, e3, e2, e1};
        *effective_flags = effective_mapping_flags(permissions, 4u);
    }
    return true;
}

bool larativa_vmm_root_is_valid(uint64_t root) {
    if (!root || (root & (LARATIVA_PAGE_SIZE - 1ULL))) return false;
    if (root == g_kernel_root) return true;
    for (uint32_t i = 0; i < g_user_space_count; ++i)
        if (g_user_space_roots[i] == root) return true;
    return false;
}


static bool audit_mark_table(uint64_t table_physical, uint32_t level, bool *out_already_seen) {
    if (!out_already_seen) return false;
    *out_already_seen = false;
    for (uint32_t i = 0; i < g_audit_seen_count; ++i) {
        if (g_audit_seen_pages[i].physical != table_physical) continue;
        /* A shared table may be reached through multiple VAs at the same level.
           Reusing a physical table at a different level is an invalid page-table graph. */
        if (g_audit_seen_pages[i].level != level) return false;
        *out_already_seen = true;
        return true;
    }
    if (g_audit_seen_count >= LARATIVA_MAX_PAGE_TABLE_PAGES) return false;
    g_audit_seen_pages[g_audit_seen_count].physical = table_physical;
    g_audit_seen_pages[g_audit_seen_count].level = level;
    ++g_audit_seen_count;
    return true;
}

/* Walk only paths whose effective U/S bit remains set at every level.
   Supports 1 GiB and 2 MiB leaves as well as ordinary 4 KiB PTEs. */
static bool audit_effective_user_subtree(uint64_t table_physical, uint32_t level,
                                         uint64_t virtual_prefix,
                                         bool *out_found_user,
                                         uint64_t *out_user_address) {
    if (!out_found_user) return false;
    if (!table_physical || (table_physical & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        level == 0 || level > 3u) return false;
    uint64_t mapped_table = 0;
    uint64_t table_flags = 0;
    if (!larativa_vmm_translate(table_physical, &mapped_table, &table_flags) ||
        mapped_table != table_physical || (table_flags & PAGE_USER)) return false;
    bool already_seen = false;
    if (!audit_mark_table(table_physical, level, &already_seen)) return false;
    if (already_seen) return true;

    volatile uint64_t *table = (volatile uint64_t *)(uintptr_t)table_physical;
    const uint32_t entry_shift = 12u + (9u * (level - 1u));
    for (uint32_t index = 0; index < 512u; ++index) {
        uint64_t entry = table[index];
        if (!(entry & PAGE_PRESENT) || !(entry & PAGE_USER)) continue;
        uint64_t address = virtual_prefix | ((uint64_t)index << entry_shift);
        if (level == 1u || (entry & PAGE_PS)) {
            *out_found_user = true;
            if (out_user_address) *out_user_address = address;
            return true;
        }
        if (!audit_effective_user_subtree(entry & PAGE_ADDR_MASK, level - 1u,
                                          address, out_found_user, out_user_address))
            return false;
        if (*out_found_user) return true;
    }
    return true;
}

static bool audit_inherited_user_mappings(volatile uint64_t *source,
                                          uint16_t private_slot,
                                          uint64_t *out_bad_address,
                                          uint64_t *out_bad_detail,
                                          bool *out_bad_is_mapping) {
    if (!source || !out_bad_is_mapping) return false;
    *out_bad_is_mapping = false;
    g_audit_seen_count = 0;
    for (uint32_t slot = 0; slot < 512u; ++slot) {
        if (slot == private_slot) continue;
        uint64_t pml4_entry = source[slot];
        if (!(pml4_entry & PAGE_PRESENT)) continue;
        if (pml4_entry & PAGE_PS) {
            if (out_bad_address) *out_bad_address = (uint64_t)slot << 39;
            if (out_bad_detail) *out_bad_detail = ((uint64_t)slot << 32) | PAGE_PS;
            return false;
        }
        if (!(pml4_entry & PAGE_USER)) continue;
        uint64_t prefix = (uint64_t)slot << 39;
        if (slot >= 256u) prefix |= 0xFFFF000000000000ULL;
        bool found_user = false;
        uint64_t bad_address = prefix;
        if (!audit_effective_user_subtree(pml4_entry & PAGE_ADDR_MASK, 3u,
                                          prefix, &found_user, &bad_address)) {
            if (out_bad_address) *out_bad_address = prefix;
            if (out_bad_detail) *out_bad_detail = ((uint64_t)slot << 32) | 0xBADu;
            return false;
        }
        if (found_user) {
            *out_bad_is_mapping = true;
            if (out_bad_address) *out_bad_address = bad_address;
            if (out_bad_detail) *out_bad_detail = slot;
            return false;
        }
    }
    return true;
}

bool larativa_vmm_space_create(uint32_t requester_task_id, uint64_t *out_root) {
    if (!out_root || !g_vmm_ready || g_user_space_count >= LARATIVA_MAX_USER_SPACES)
        return false;
    *out_root = 0;
    if (g_current_root != g_kernel_root ||
        (larativa_read_cr3() & PAGE_ADDR_MASK) != g_kernel_root) {
        larativa_security_log_event(requester_task_id,
            LARATIVA_SECURITY_INHERITED_PAGE_TABLE_INVALID,
            g_current_root, larativa_read_cr3() & PAGE_ADDR_MASK,
            "REJECT_SPACE_CREATE_OUTSIDE_KERNEL_ROOT");
        return false;
    }
    volatile uint64_t *source = (volatile uint64_t *)(uintptr_t)g_kernel_root;
    if (g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET) {
        if (!larativa_vmm_select_user_pml4_slot(source, &g_user_pml4_slot)) {
            larativa_serial_write("[MMU] No free canonical user PML4 slot is available.\n");
            larativa_security_log_event(requester_task_id,
                LARATIVA_SECURITY_INHERITED_PAGE_TABLE_INVALID, g_kernel_root, 0,
                "REJECT_ADDRESS_SPACE_NO_SLOT");
            return false;
        }
        larativa_serial_write("[MMU] Selected free user PML4 slot ");
        larativa_serial_write_u64(g_user_pml4_slot);
        larativa_serial_write(" for isolated process mappings.\n");
    }
    if (source[g_user_pml4_slot] & PAGE_PRESENT) {
        larativa_serial_write("[MMU] Selected user PML4 slot became occupied; refusing address-space clone.\n");
        larativa_security_log_event(requester_task_id,
            LARATIVA_SECURITY_INHERITED_PAGE_TABLE_INVALID,
            (uint64_t)g_user_pml4_slot << 39, source[g_user_pml4_slot],
            "REJECT_ADDRESS_SPACE_SLOT_OCCUPIED");
        return false;
    }

    uint64_t bad_user_address = 0;
    uint64_t bad_detail = 0;
    bool bad_is_mapping = false;
    if (!audit_inherited_user_mappings(source, g_user_pml4_slot,
                                       &bad_user_address, &bad_detail, &bad_is_mapping)) {
        larativa_security_log_event(requester_task_id,
            bad_is_mapping ? LARATIVA_SECURITY_INHERITED_USER_MAPPING
                           : LARATIVA_SECURITY_INHERITED_PAGE_TABLE_INVALID,
            bad_user_address, bad_detail,
            bad_is_mapping ? "REJECT_ADDRESS_SPACE_USER_MAPPING"
                           : "REJECT_ADDRESS_SPACE_INVALID_TABLE");
        larativa_serial_write("[MMU] Refusing process root: inherited page-table audit failed.\n");
        return false;
    }

    uint64_t root_phys = allocate_table_page();
    if (!root_phys) return false;
    volatile uint64_t *destination = (volatile uint64_t *)(uintptr_t)root_phys;
    for (uint32_t i = 0; i < 512u; ++i) {
        if (i == g_user_pml4_slot) {
            destination[i] = 0;
        } else {
            /* Inherited kernel/firmware mappings remain supervisor-only in every process root. */
            destination[i] = source[i] & ~PAGE_USER;
        }
    }
    g_user_space_roots[g_user_space_count++] = root_phys;
    *out_root = root_phys;
    return true;
}


uint64_t larativa_vmm_user_region_base(void) {
    if (g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET) return 0;
    return larativa_vmm_user_region_base_for_slot(g_user_pml4_slot);
}

bool larativa_vmm_space_map_user_page(uint64_t root, uint64_t virtual_address,
                                      uint64_t physical_address, uint32_t flags) {
    if (!larativa_vmm_root_is_valid(root) || root == g_kernel_root ||
        root == g_current_root || (larativa_read_cr3() & PAGE_ADDR_MASK) == root ||
        g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET ||
        !(flags & LARATIVA_VM_USER) || !vm_flags_valid(flags) ||
        ((flags & LARATIVA_VM_WRITE) && (flags & LARATIVA_VM_EXEC)) ||
        ((virtual_address >> 39) & 0x1FFu) != g_user_pml4_slot ||
        ((virtual_address >> 47) & 1ULL) != 0 ||
        (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (physical_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0) {
        larativa_security_log_event(current_security_task_id(),
            LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
            virtual_address, flags, "REJECT_USER_MAP");
        return false;
    }
    uint64_t saved_root = g_current_root;
    g_current_root = root;
    bool result = map_page_internal(virtual_address, physical_address, flags, true);
    g_current_root = saved_root;
    return result;
}

bool larativa_vmm_space_protect_user_page(uint64_t root, uint64_t virtual_address,
                                          uint32_t flags) {
    if (!larativa_vmm_root_is_valid(root) || root == g_kernel_root ||
        root == g_current_root || (larativa_read_cr3() & PAGE_ADDR_MASK) == root ||
        g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET ||
        !(flags & LARATIVA_VM_USER) || !vm_flags_valid(flags) ||
        ((flags & LARATIVA_VM_WRITE) && (flags & LARATIVA_VM_EXEC)) ||
        ((virtual_address >> 39) & 0x1FFu) != g_user_pml4_slot ||
        ((virtual_address >> 47) & 1ULL) != 0 ||
        (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (!(flags & LARATIVA_VM_EXEC) && !g_nx_available)) {
        larativa_security_log_event(current_security_task_id(),
            LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
            virtual_address, flags, "REJECT_USER_PROTECT");
        return false;
    }
    uint64_t saved_root = g_current_root;
    g_current_root = root;
    uint64_t *pte = NULL;
    bool ok = get_leaf_entry(virtual_address, false, false, false, &pte) &&
              pte && (*pte & PAGE_PRESENT) && (*pte & PAGE_USER);
    if (ok) {
        uint64_t address = *pte & PAGE_ADDR_MASK;
        uint64_t retained = *pte & (PAGE_PWT | PAGE_PCD | PAGE_ACCESSED |
                                    PAGE_DIRTY | PAGE_GLOBAL | (1ULL << 7));
        *pte = address | retained | flags_to_pte(flags);
        larativa_invlpg(virtual_address);
    }
    g_current_root = saved_root;
    if (!ok)
        larativa_security_log_event(current_security_task_id(),
            LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
            virtual_address, flags, "REJECT_USER_PROTECT_TARGET");
    return ok;
}


static bool user_table_subtree_empty(uint64_t table_physical, uint32_t level) {
    if (!table_physical || level == 0 ||
        (table_physical & (LARATIVA_PAGE_SIZE - 1ULL)) != 0) return false;
    volatile uint64_t *table = (volatile uint64_t *)(uintptr_t)table_physical;
    for (uint32_t i = 0; i < 512u; ++i) {
        uint64_t entry = table[i];
        if (!(entry & PAGE_PRESENT)) continue;
        if (level == 1u || (entry & PAGE_PS)) return false;
        if (!user_table_subtree_empty(entry & PAGE_ADDR_MASK, level - 1u)) return false;
    }
    return true;
}

static bool free_empty_user_table_subtree(uint64_t table_physical, uint32_t level) {
    if (!table_physical || level == 0 ||
        (table_physical & (LARATIVA_PAGE_SIZE - 1ULL)) != 0) return false;
    volatile uint64_t *table = (volatile uint64_t *)(uintptr_t)table_physical;
    if (level > 1u) {
        for (uint32_t i = 0; i < 512u; ++i) {
            uint64_t entry = table[i];
            if (!(entry & PAGE_PRESENT)) continue;
            if (entry & PAGE_PS) return false;
            uint64_t child = entry & PAGE_ADDR_MASK;
            if (!free_empty_user_table_subtree(child, level - 1u)) return false;
            table[i] = 0;
        }
    } else {
        for (uint32_t i = 0; i < 512u; ++i)
            if (table[i] & PAGE_PRESENT) return false;
    }
    return larativa_phys_free_pages(table_physical, 1u);
}

bool larativa_vmm_space_unmap_user_page(uint64_t root, uint64_t virtual_address,
                                        uint64_t *out_physical_address) {
    if (!larativa_vmm_root_is_valid(root) || root == g_kernel_root ||
        g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET ||
        ((virtual_address >> 39) & 0x1FFu) != g_user_pml4_slot ||
        ((virtual_address >> 47) & 1ULL) != 0 ||
        (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (g_current_root == root) || ((larativa_read_cr3() & PAGE_ADDR_MASK) == root)) {
        larativa_security_log_event(current_security_task_id(),
            LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
            virtual_address, root, "REJECT_USER_UNMAP_ARGUMENTS");
        return false;
    }

    uint64_t saved_root = g_current_root;
    g_current_root = root;
    uint64_t *leaf = NULL;
    bool ok = get_leaf_entry(virtual_address, false, false, false, &leaf) &&
              leaf && (*leaf & PAGE_PRESENT) && (*leaf & PAGE_USER);
    if (ok) {
        uint64_t physical = *leaf & PAGE_ADDR_MASK;
        *leaf = 0;
        larativa_invlpg(virtual_address);
        if (out_physical_address) *out_physical_address = physical;
    }
    g_current_root = saved_root;
    if (!ok)
        larativa_security_log_event(current_security_task_id(),
            LARATIVA_SECURITY_PROCESS_USER_MAPPING_REJECTED,
            virtual_address, root, "REJECT_USER_UNMAP_TARGET");
    return ok;
}

bool larativa_vmm_space_destroy(uint64_t root) {
    if (!larativa_vmm_root_is_valid(root) || root == g_kernel_root ||
        root == g_current_root || (larativa_read_cr3() & PAGE_ADDR_MASK) == root ||
        g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET) return false;

    uint32_t root_index = LARATIVA_MAX_USER_SPACES;
    for (uint32_t i = 0; i < g_user_space_count; ++i) {
        if (g_user_space_roots[i] == root) { root_index = i; break; }
    }
    if (root_index == LARATIVA_MAX_USER_SPACES) return false;

    volatile uint64_t *pml4 = (volatile uint64_t *)(uintptr_t)root;
    uint64_t slot_entry = pml4[g_user_pml4_slot];
    if (slot_entry & PAGE_PRESENT) {
        uint64_t subtree = slot_entry & PAGE_ADDR_MASK;
        if (slot_entry & PAGE_PS || !user_table_subtree_empty(subtree, 3u)) return false;
        if (!free_empty_user_table_subtree(subtree, 3u)) return false;
        pml4[g_user_pml4_slot] = 0;
    }

    if (!larativa_phys_free_pages(root, 1u)) return false;
    g_user_space_roots[root_index] = g_user_space_roots[g_user_space_count - 1u];
    g_user_space_roots[g_user_space_count - 1u] = 0;
    --g_user_space_count;
    return true;
}

bool larativa_vmm_space_translate(uint64_t root, uint64_t virtual_address,
                                  uint64_t *physical_address, uint64_t *effective_flags) {
    if (!larativa_vmm_root_is_valid(root)) return false;
    uint64_t saved_root = g_current_root;
    g_current_root = root;
    bool result = larativa_vmm_translate(virtual_address, physical_address, effective_flags);
    g_current_root = saved_root;
    return result;
}

bool larativa_vmm_space_user_range(uint64_t root, uint64_t address, uint64_t length,
                                   bool require_write, bool require_execute) {
    if (!larativa_vmm_root_is_valid(root) || root == g_kernel_root ||
        g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET || length == 0 ||
        address > UINT64_MAX - (length - 1u)) return false;
    uint64_t last = address + length - 1u;
    if (((address >> 39) & 0x1FFu) != g_user_pml4_slot ||
        ((last >> 39) & 0x1FFu) != g_user_pml4_slot ||
        ((address >> 47) & 1ULL) || ((last >> 47) & 1ULL)) return false;
    uint64_t page = address & ~(LARATIVA_PAGE_SIZE - 1ULL);
    uint64_t last_page = last & ~(LARATIVA_PAGE_SIZE - 1ULL);
    for (;;) {
        uint64_t flags = 0;
        if (!larativa_vmm_space_translate(root, page, NULL, &flags) ||
            !(flags & PAGE_USER) ||
            (require_write && !(flags & PAGE_WRITE)) ||
            (require_execute && (flags & PAGE_NX))) return false;
        if (page == last_page) break;
        if (page > UINT64_MAX - LARATIVA_PAGE_SIZE) return false;
        page += LARATIVA_PAGE_SIZE;
    }
    return true;
}

bool larativa_vmm_activate_root(uint64_t root) {
    if (!larativa_vmm_root_is_valid(root) || !g_vmm_ready) return false;
    g_current_root = root;
    larativa_write_cr3(root);
    return (larativa_read_cr3() & PAGE_ADDR_MASK) == root;
}

uint64_t larativa_vmm_current_root(void) { return g_current_root; }
bool larativa_vmm_nx_available(void) { return g_nx_available; }
