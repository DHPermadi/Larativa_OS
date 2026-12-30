#ifndef LARATIVA_XHCI_RING_H
#define LARATIVA_XHCI_RING_H

#include <stdbool.h>
#include <stdint.h>
#include "../../include/larativa_kernel.h"

#define LARATIVA_XHCI_TRB_COUNT 256u
#define LARATIVA_XHCI_LINK_TRB_INDEX (LARATIVA_XHCI_TRB_COUNT - 1u)

typedef struct LARATIVA_PACKED {
    uint64_t parameter;
    uint32_t status;
    uint32_t control;
} larativa_xhci_trb_t;

typedef struct LARATIVA_ALIGNED(64) {
    larativa_xhci_trb_t entries[LARATIVA_XHCI_TRB_COUNT];
    uint16_t enqueue_index;
    uint16_t dequeue_index;
    uint16_t used_count;
    uint8_t producer_cycle;
    uint8_t consumer_cycle;
    bool initialized;
    uint64_t physical_base;
} larativa_xhci_ring_t;

_Static_assert(sizeof(larativa_xhci_trb_t) == 16u, "xHCI TRB must be 16 bytes");
_Static_assert(sizeof(((larativa_xhci_ring_t *)0)->entries) == 4096u, "xHCI ring array must be one page");

bool larativa_xhci_ring_init(larativa_xhci_ring_t *ring, uint64_t physical_base);
bool larativa_xhci_ring_push(larativa_xhci_ring_t *ring, const larativa_xhci_trb_t *trb,
                             uint16_t *out_index, uint8_t *out_cycle);
/* Reclaim only after the controller reports completion for these submitted TRBs. */
bool larativa_xhci_ring_reclaim(larativa_xhci_ring_t *ring, uint16_t completed_trbs);

#endif
