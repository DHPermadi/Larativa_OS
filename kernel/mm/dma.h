#ifndef LARATIVA_DMA_H
#define LARATIVA_DMA_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t virtual_base;
    uint64_t physical_base;
    uint64_t size_bytes;
    uint64_t page_count;
    bool active;
} larativa_dma_region_t;

/* The allocator refuses DMA when an IOMMU is present until domain mapping exists. */
bool larativa_dma_region_allocate(const char *tag, uint64_t page_count,
                                  uint64_t alignment_pages, uint64_t dma_address_mask,
                                  bool iommu_present, larativa_dma_region_t *out_region);
bool larativa_dma_region_release(larativa_dma_region_t *region);

#endif
