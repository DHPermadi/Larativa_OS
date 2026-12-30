#include "memory.h"
#include "../include/larativa_kernel.h"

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

    larativa_serial_write("[TEST] Page-table manager: user mapping + read-only protection...\n");
    const uint64_t user_test_va = 0x0000400000000000ULL;
    uint64_t user_test_page = larativa_phys_alloc_pages(1, 1, "self-test-user-page", false);
    if (!user_test_page) return false;
    bool mapped = larativa_vmm_map_page(user_test_va, user_test_page,
                                        LARATIVA_VM_USER | LARATIVA_VM_WRITE);
    uint64_t translated = 0, effective_flags = 0;
    bool translated_ok = mapped && larativa_vmm_translate(user_test_va, &translated, &effective_flags) &&
                         translated == user_test_page && (effective_flags & (1ULL << 2)) &&
                         (effective_flags & (1ULL << 1)) && (effective_flags & (1ULL << 63));
    bool protected_ok = translated_ok && larativa_vmm_protect_page(user_test_va, LARATIVA_VM_USER) &&
                        larativa_vmm_translate(user_test_va, &translated, &effective_flags) &&
                        translated == user_test_page && (effective_flags & (1ULL << 2)) &&
                        !(effective_flags & (1ULL << 1)) && (effective_flags & (1ULL << 63));
    bool unmapped = protected_ok && larativa_vmm_unmap_page(user_test_va);
    bool released = unmapped && larativa_phys_free_pages(user_test_page, 1);
    if (!released) {
        larativa_serial_write("[FAIL] Page-table mapping/protection test failed.\n");
        return false;
    }
    larativa_serial_write("[PASS] PML4/PDPT/PD/PT mapping, translation and read-only protection.\n");

    larativa_serial_write("[TEST] Guard pages: create two-page stack and verify both guards...\n");
    larativa_guarded_stack_t test_stack = {0};
    if (!larativa_guarded_stack_create(2, &test_stack)) {
        larativa_serial_write("[FAIL] Guarded stack creation failed.\n");
        return false;
    }
    bool guards_ok = larativa_guarded_stack_verify(&test_stack);
    bool destroyed = larativa_guarded_stack_destroy(&test_stack);
    if (!guards_ok || !destroyed) {
        larativa_serial_write("[FAIL] Guard-page verification/release failed.\n");
        return false;
    }
    larativa_serial_write("[PASS] Low/high guard pages remain unmapped; stack pages mapped.\n");
    larativa_serial_write("[INFO] Tests validate mappings, not an actual stack-overflow exception yet.\n");
    return true;
}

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
