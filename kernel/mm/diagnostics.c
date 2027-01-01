#include "memory.h"
#include "user_layout.h"
#include "../include/larativa_kernel.h"

#define TEST_PTE_PRESENT (1ULL << 0)
#define TEST_PTE_WRITE   (1ULL << 1)
#define TEST_PTE_USER    (1ULL << 2)

#ifdef LARATIVA_MEMORY_BOUNDARY_TEST
static void test_zero_bytes(void *memory, uint64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)memory;
    for (uint64_t i = 0; i < length; ++i) bytes[i] = 0;
}

static bool test_inherited_user_mapping_rejection(void) {
    uint64_t root = larativa_vmm_current_root();
    if (!root || (root & (LARATIVA_PAGE_SIZE - 1ULL))) return false;
    volatile uint64_t *pml4 = (volatile uint64_t *)(uintptr_t)root;
    uint16_t private_slot = LARATIVA_USER_PML4_SLOT_UNSET;
    if (!larativa_vmm_select_user_pml4_slot(pml4, &private_slot)) return false;

    uint16_t malicious_slot = LARATIVA_USER_PML4_SLOT_UNSET;
    for (uint16_t slot = LARATIVA_USER_PML4_FIRST_SLOT;
         slot <= LARATIVA_USER_PML4_LAST_SLOT; ++slot) {
        if (slot == private_slot || slot == LARATIVA_DIAGNOSTICS_PML4_SLOT) continue;
        if (!(pml4[slot] & TEST_PTE_PRESENT)) {
            malicious_slot = slot;
            break;
        }
    }
    if (malicious_slot == LARATIVA_USER_PML4_SLOT_UNSET) return false;

    uint64_t pages[4] = {0};
    bool allocated = true;
    for (uint32_t i = 0; i < 4u; ++i) {
        pages[i] = larativa_phys_alloc_pages(1u, 1u, "vmm-inherited-user-test", false);
        if (!pages[i]) {
            allocated = false;
            break;
        }
        test_zero_bytes((void *)(uintptr_t)pages[i], LARATIVA_PAGE_SIZE);
    }
    if (!allocated) {
        for (uint32_t i = 0; i < 4u; ++i)
            if (pages[i]) (void)larativa_phys_free_pages(pages[i], 1u);
        return false;
    }

    volatile uint64_t *pdpt = (volatile uint64_t *)(uintptr_t)pages[0];
    volatile uint64_t *pd = (volatile uint64_t *)(uintptr_t)pages[1];
    volatile uint64_t *pt = (volatile uint64_t *)(uintptr_t)pages[2];
    pdpt[0] = pages[1] | TEST_PTE_PRESENT | TEST_PTE_WRITE | TEST_PTE_USER;
    pd[0] = pages[2] | TEST_PTE_PRESENT | TEST_PTE_WRITE | TEST_PTE_USER;
    pt[0] = pages[3] | TEST_PTE_PRESENT | TEST_PTE_USER;

    uint64_t before = larativa_security_event_count(LARATIVA_SECURITY_INHERITED_USER_MAPPING);
    uint64_t rejected_root = 0;
    pml4[malicious_slot] = pages[0] | TEST_PTE_PRESENT | TEST_PTE_WRITE | TEST_PTE_USER;

    bool rejected = !larativa_vmm_space_create(0xFFFFFFFDu, &rejected_root) &&
                    rejected_root == 0u;
    pml4[malicious_slot] = 0;
    (void)larativa_vmm_activate_root(root);

    bool logged = larativa_security_event_count(LARATIVA_SECURITY_INHERITED_USER_MAPPING) ==
                  before + 1u;
    for (uint32_t i = 0; i < 4u; ++i)
        if (!larativa_phys_free_pages(pages[i], 1u)) return false;

    if (!rejected || !logged) {
        larativa_serial_write("[FAIL] Inherited USER mapping was not rejected and logged.\n");
        return false;
    }
    larativa_serial_write("[PASS] Inherited effective-USER mapping outside private slot rejected and logged.\n");
    return true;
}

#endif

bool larativa_memory_self_test(void) {
    larativa_serial_write("\n[TEST] Physical allocator: allocate/free three pages...\n");
    uint64_t test_pages = larativa_phys_alloc_pages(3, 1, "self-test-frames", false);
    if (!test_pages) {
        larativa_serial_write("[FAIL] Physical page allocation test failed.\n");
        return false;
    }
    if (!larativa_phys_free_pages(test_pages, 3)) {
        larativa_serial_write("[FAIL] Physical page release test failed.\n");
        return false;
    }
    larativa_serial_write("[PASS] Physical page allocate/free.\n");

    larativa_serial_write("[TEST] Guard pages: create two-page stack and verify both guards...\n");
    larativa_guarded_stack_t test_stack = {0};
    if (!larativa_guarded_stack_create(2, &test_stack)) {
        larativa_serial_write("[FAIL] Guarded stack creation failed.\n");
        return false;
    }
    bool guards_ok = larativa_guarded_stack_verify(&test_stack);
    bool stack_destroyed = larativa_guarded_stack_destroy(&test_stack);
    if (!guards_ok || !stack_destroyed) {
        larativa_serial_write("[FAIL] Guard-page verification/release failed.\n");
        return false;
    }
    larativa_serial_write("[PASS] Low/high guard pages remain unmapped; stack pages mapped.\n");
    larativa_serial_write("[INFO] Tests validate mappings, not an actual stack-overflow exception yet.\n");
    return true;
}

#ifdef LARATIVA_MEMORY_BOUNDARY_TEST
bool larativa_vmm_boundary_self_test(void) {
    larativa_serial_write("\n[TEST] Inherited process-address-space USER mapping audit...\n");
    if (!test_inherited_user_mapping_rejection()) return false;

    larativa_serial_write("[TEST] Per-process mapping API and supervisor default-deny...\n");
    uint64_t user_test_page = larativa_phys_alloc_pages(1, 1, "self-test-user-page", false);
    if (!user_test_page) return false;
    uint64_t test_root = 0;
    if (!larativa_vmm_space_create(0xFFFFFFFEu, &test_root)) {
        (void)larativa_phys_free_pages(user_test_page, 1);
        larativa_serial_write("[FAIL] Isolated test address-space creation failed.\n");
        return false;
    }
    uint64_t user_base = larativa_vmm_user_region_base();
    const uint64_t user_test_va = user_base + 0x300000ULL;
    bool kernel_api_denied = !larativa_vmm_map_page(user_test_va, user_test_page,
                                                    LARATIVA_VM_USER | LARATIVA_VM_WRITE);
    bool outside_slot_denied = !larativa_vmm_space_map_user_page(test_root,
        user_base + (1ULL << 39), user_test_page, LARATIVA_VM_USER | LARATIVA_VM_WRITE);
    bool mapped = larativa_vmm_space_map_user_page(test_root, user_test_va, user_test_page,
                                                   LARATIVA_VM_USER | LARATIVA_VM_WRITE);
    uint64_t translated = 0, effective_flags = 0;
    bool translated_ok = mapped &&
        larativa_vmm_space_translate(test_root, user_test_va, &translated, &effective_flags) &&
        translated == user_test_page && (effective_flags & (1ULL << 2)) &&
        (effective_flags & (1ULL << 1)) && (effective_flags & (1ULL << 63));
    bool protected_ok = translated_ok &&
        larativa_vmm_space_protect_user_page(test_root, user_test_va, LARATIVA_VM_USER) &&
        larativa_vmm_space_translate(test_root, user_test_va, &translated, &effective_flags) &&
        translated == user_test_page && (effective_flags & (1ULL << 2)) &&
        !(effective_flags & (1ULL << 1)) && (effective_flags & (1ULL << 63));
    uint64_t unmapped_page = 0;
    bool unmapped = protected_ok &&
        larativa_vmm_space_unmap_user_page(test_root, user_test_va, &unmapped_page) &&
        unmapped_page == user_test_page;
    bool destroyed = unmapped && larativa_vmm_space_destroy(test_root);
    bool released = destroyed && larativa_phys_free_pages(user_test_page, 1);
    if (!kernel_api_denied || !outside_slot_denied || !released) {
        larativa_serial_write("[FAIL] Kernel/user mapping separation or user permission test failed.\n");
        return false;
    }
    larativa_serial_write("[PASS] Kernel mapping API denies USER; process API confines USER to private slot.\n");
    larativa_serial_write("[PASS] Effective parent/leaf USER+WRITE+NX and read-only protection verified.\n");
    return true;
}
#endif

void larativa_memory_diagnostics_dump(void) {
    larativa_serial_write("\n==============================================\n");
    larativa_serial_write(" LARATIVA OS | MEMORY DIAGNOSTICS\n");
    larativa_serial_write("==============================================\n");
    larativa_phys_dump_stats();
    larativa_serial_write("[MMU] Active PML4 root: 0x");
    larativa_serial_write_hex64(larativa_vmm_current_root());
    larativa_serial_write("\n[MMU] NX capability: ");
    larativa_serial_write(larativa_vmm_nx_available() ? "yes\n" : "no\n");
    larativa_phys_report_leaks();
    larativa_serial_write("==============================================\n");
}
