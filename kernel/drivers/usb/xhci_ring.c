#include "xhci_ring.h"

#define XHCI_TRB_CYCLE (1u << 0)
#define XHCI_TRB_TOGGLE_CYCLE (1u << 1)
#define XHCI_TRB_TYPE_LINK (6u << 10)

static void zero_bytes(void *ptr, uint64_t length) {
    volatile uint8_t *p = (volatile uint8_t *)ptr;
    for (uint64_t i = 0; i < length; ++i) p[i] = 0;
}

bool larativa_xhci_ring_init(larativa_xhci_ring_t *ring, uint64_t physical_base) {
    if (!ring || physical_base == 0 || (physical_base & 0x3Fu) != 0 ||
        (physical_base & ~0x000FFFFFFFFFFFFFULL) != 0) return false;
    zero_bytes(ring, sizeof(*ring));
    ring->physical_base = physical_base;
    ring->producer_cycle = 1u;
    ring->consumer_cycle = 1u;
    ring->initialized = true;
    return true;
}

bool larativa_xhci_ring_push(larativa_xhci_ring_t *ring, const larativa_xhci_trb_t *trb,
                             uint16_t *out_index, uint8_t *out_cycle) {
    if (!ring || !trb || !ring->initialized ||
        ring->enqueue_index >= LARATIVA_XHCI_LINK_TRB_INDEX ||
        ring->used_count >= LARATIVA_XHCI_LINK_TRB_INDEX)
        return false;
    uint16_t index = ring->enqueue_index;
    ring->entries[index] = *trb;
    ring->entries[index].control = (ring->entries[index].control & ~XHCI_TRB_CYCLE) |
                                  (ring->producer_cycle ? XHCI_TRB_CYCLE : 0u);
    if (out_index) *out_index = index;
    if (out_cycle) *out_cycle = ring->producer_cycle;
    ++ring->used_count;
    ++ring->enqueue_index;
    if (ring->enqueue_index == LARATIVA_XHCI_LINK_TRB_INDEX) {
        larativa_xhci_trb_t *link = &ring->entries[LARATIVA_XHCI_LINK_TRB_INDEX];
        link->parameter = ring->physical_base;
        link->status = 0;
        link->control = XHCI_TRB_TYPE_LINK | XHCI_TRB_TOGGLE_CYCLE |
                        (ring->producer_cycle ? XHCI_TRB_CYCLE : 0u);
        ring->enqueue_index = 0;
        ring->producer_cycle ^= 1u;
    }
    return true;
}


bool larativa_xhci_ring_reclaim(larativa_xhci_ring_t *ring, uint16_t completed_trbs) {
    if (!ring || !ring->initialized || completed_trbs == 0u ||
        completed_trbs > ring->used_count) return false;
    for (uint16_t i = 0; i < completed_trbs; ++i) {
        ++ring->dequeue_index;
        if (ring->dequeue_index == LARATIVA_XHCI_LINK_TRB_INDEX) {
            ring->dequeue_index = 0;
            ring->consumer_cycle ^= 1u;
        }
    }
    ring->used_count = (uint16_t)(ring->used_count - completed_trbs);
    return true;
}
