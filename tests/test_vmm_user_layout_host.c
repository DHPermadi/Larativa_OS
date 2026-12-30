#include <assert.h>
#include <stdio.h>
#include "../kernel/mm/user_layout.h"

int main(void) {
    uint64_t pml4[512] = {0};
    uint16_t slot = LARATIVA_USER_PML4_SLOT_UNSET;

    pml4[1] = LARATIVA_PML4_PAGE_PRESENT; /* Firmware already owns slot 1. */
    pml4[2] = LARATIVA_PML4_PAGE_PRESENT; /* Another firmware mapping. */
    assert(larativa_vmm_select_user_pml4_slot(pml4, &slot));
    assert(slot == 3u);
    assert(larativa_vmm_user_region_base_for_slot(slot) == (3ULL << 39));

    /* Slot 128 is reserved even when currently absent in the source root. */
    for (uint16_t i = 1; i <= 127u; ++i) pml4[i] = LARATIVA_PML4_PAGE_PRESENT;
    for (uint16_t i = 129; i <= 255u; ++i) pml4[i] = LARATIVA_PML4_PAGE_PRESENT;
    assert(!larativa_vmm_select_user_pml4_slot(pml4, &slot));
    assert(larativa_vmm_user_region_base_for_slot(128u) == 0u);
    assert(larativa_vmm_user_region_base_for_slot(0u) == 0u);
    assert(larativa_vmm_user_region_base_for_slot(256u) == 0u);

    /* The highest valid lower-half slot remains canonical. */
    pml4[255] = 0;
    assert(larativa_vmm_select_user_pml4_slot(pml4, &slot));
    assert(slot == 255u);
    assert(larativa_vmm_user_region_base_for_slot(slot) == 0x00007F8000000000ULL);

    puts("PASS: user PML4 slot selection skips firmware-owned entries and diagnostic slot 128");
    return 0;
}
