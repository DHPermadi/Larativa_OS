#include "memory.h"
#include "user_layout.h"
#include "../include/larativa_kernel.h"
#include "../arch/x86_64/cpu.h"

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

bool larativa_vmm_map_page(uint64_t virtual_address, uint64_t physical_address,
                           uint32_t flags) {
    if ((virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (physical_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (physical_address & ~PAGE_ADDR_MASK) != 0 ||
        ((flags & LARATIVA_VM_USER) && ((virtual_address >> 47) & 1ULL))) return false;
    /* Once selected, the user PML4 slot is reserved against later kernel mappings.
       Per-process roots may populate it through space_map_user_page(). */
    if (!(flags & LARATIVA_VM_USER) && g_user_pml4_slot != LARATIVA_USER_PML4_SLOT_UNSET &&
        g_current_root == g_kernel_root &&
        ((virtual_address >> 39) & 0x1FFu) == g_user_pml4_slot) return false;
    if (!(flags & LARATIVA_VM_EXEC) && !g_nx_available) return false;
    uint64_t *pte = NULL;
    if (!get_leaf_entry(virtual_address, true, (flags & LARATIVA_VM_USER) != 0, (flags & LARATIVA_VM_EXEC) != 0, &pte)) return false;
    if (*pte & PAGE_PRESENT) return false;
    *pte = physical_address | flags_to_pte(flags);
    larativa_invlpg(virtual_address);
    return true;
}

bool larativa_vmm_unmap_page(uint64_t virtual_address) {
    if ((virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0) return false;
    if (!larativa_vmm_translate(virtual_address, NULL, NULL)) return false;
    uint64_t *pte = NULL;
    if (!get_leaf_entry(virtual_address, true, false, false, &pte) || !(*pte & PAGE_PRESENT)) return false;
    *pte = 0;
    larativa_invlpg(virtual_address);
    return true;
}

bool larativa_vmm_protect_page(uint64_t virtual_address, uint32_t flags) {
    if ((virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        ((flags & LARATIVA_VM_USER) && ((virtual_address >> 47) & 1ULL))) return false;
    if (!(flags & LARATIVA_VM_EXEC) && !g_nx_available) return false;
    if (!larativa_vmm_translate(virtual_address, NULL, NULL)) return false;
    uint64_t *pte = NULL;
    if (!get_leaf_entry(virtual_address, true, (flags & LARATIVA_VM_USER) != 0, (flags & LARATIVA_VM_EXEC) != 0, &pte) ||
        !(*pte & PAGE_PRESENT)) return false;
    uint64_t address = *pte & PAGE_ADDR_MASK;
    uint64_t retained = *pte & (PAGE_PWT | PAGE_PCD | PAGE_ACCESSED | PAGE_DIRTY | PAGE_GLOBAL | (1ULL << 7));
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
        if (effective_flags) *effective_flags = e3 & ~PAGE_ADDR_MASK;
        return true;
    }
    uint64_t *pd = table_pointer(e3);
    uint64_t e2 = pd[(virtual_address >> 21) & 0x1FFu];
    if (!(e2 & PAGE_PRESENT)) return false;
    if (e2 & PAGE_PS) {
        if (physical_address) *physical_address = (e2 & PAGE_2M_ADDR_MASK) | (virtual_address & 0x1FFFFFULL);
        if (effective_flags) *effective_flags = e2 & ~PAGE_ADDR_MASK;
        return true;
    }
    uint64_t *pt = table_pointer(e2);
    uint64_t e1 = pt[(virtual_address >> 12) & 0x1FFu];
    if (!(e1 & PAGE_PRESENT)) return false;
    if (physical_address) *physical_address = (e1 & PAGE_ADDR_MASK) | (virtual_address & 0xFFFULL);
    if (effective_flags) *effective_flags = e1 & ~PAGE_ADDR_MASK;
    return true;
}

bool larativa_vmm_root_is_valid(uint64_t root) {
    if (!root || (root & (LARATIVA_PAGE_SIZE - 1ULL))) return false;
    if (root == g_kernel_root) return true;
    for (uint32_t i = 0; i < g_user_space_count; ++i)
        if (g_user_space_roots[i] == root) return true;
    return false;
}


bool larativa_vmm_space_create(uint64_t *out_root) {
    if (!out_root || !g_vmm_ready || g_user_space_count >= LARATIVA_MAX_USER_SPACES)
        return false;
    volatile uint64_t *source = (volatile uint64_t *)(uintptr_t)g_kernel_root;
    if (g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET) {
        if (!larativa_vmm_select_user_pml4_slot(source, &g_user_pml4_slot)) {
            larativa_serial_write("[MMU] No free canonical user PML4 slot is available.\n");
            return false;
        }
        larativa_serial_write("[MMU] Selected free user PML4 slot ");
        larativa_serial_write_u64(g_user_pml4_slot);
        larativa_serial_write(" for isolated process mappings.\n");
    }
    if (source[g_user_pml4_slot] & PAGE_PRESENT) {
        larativa_serial_write("[MMU] Selected user PML4 slot became occupied; refusing address-space clone.\n");
        return false;
    }

    uint64_t root_phys = allocate_table_page();
    if (!root_phys) return false;
    volatile uint64_t *destination = (volatile uint64_t *)(uintptr_t)root_phys;
    for (uint32_t i = 0; i < 512u; ++i)
        destination[i] = (i == g_user_pml4_slot) ? 0u : source[i];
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
        g_user_pml4_slot == LARATIVA_USER_PML4_SLOT_UNSET ||
        !(flags & LARATIVA_VM_USER) ||
        ((virtual_address >> 39) & 0x1FFu) != g_user_pml4_slot ||
        ((virtual_address >> 47) & 1ULL) != 0 ||
        (virtual_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        (physical_address & (LARATIVA_PAGE_SIZE - 1ULL)) != 0)
        return false;
    uint64_t saved_root = g_current_root;
    g_current_root = root;
    bool result = larativa_vmm_map_page(virtual_address, physical_address, flags);
    g_current_root = saved_root;
    return result;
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
        (g_current_root == root) || ((larativa_read_cr3() & PAGE_ADDR_MASK) == root))
        return false;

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
