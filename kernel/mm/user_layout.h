#ifndef LARATIVA_USER_LAYOUT_H
#define LARATIVA_USER_LAYOUT_H

#include <stdbool.h>
#include <stdint.h>

#define LARATIVA_USER_PML4_SLOT_UNSET 0xFFFFu
#define LARATIVA_DIAGNOSTICS_PML4_SLOT 128u
#define LARATIVA_USER_PML4_FIRST_SLOT 1u
#define LARATIVA_USER_PML4_LAST_SLOT 255u
#define LARATIVA_PML4_PAGE_PRESENT (1ULL << 0)

/*
 * Select a canonical lower-half PML4 slot that is genuinely unused by the
 * active kernel/firmware root. Slot 128 is held for the MMU diagnostic VA.
 * Never assume a particular firmware leaves slot 1 or slot 2 available.
 */
static inline bool larativa_vmm_select_user_pml4_slot(const volatile uint64_t *pml4,
                                                       uint16_t *out_slot) {
    if (!pml4 || !out_slot) return false;
    for (uint16_t slot = LARATIVA_USER_PML4_FIRST_SLOT;
         slot <= LARATIVA_USER_PML4_LAST_SLOT; ++slot) {
        if (slot == LARATIVA_DIAGNOSTICS_PML4_SLOT) continue;
        if ((pml4[slot] & LARATIVA_PML4_PAGE_PRESENT) == 0) {
            *out_slot = slot;
            return true;
        }
    }
    return false;
}

static inline uint64_t larativa_vmm_user_region_base_for_slot(uint16_t slot) {
    if (slot < LARATIVA_USER_PML4_FIRST_SLOT ||
        slot > LARATIVA_USER_PML4_LAST_SLOT ||
        slot == LARATIVA_DIAGNOSTICS_PML4_SLOT) return 0;
    return ((uint64_t)slot << 39);
}

#endif
