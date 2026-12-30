#include "dma.h"
#include "memory.h"

#define DMA_PAGE_SIZE 4096ULL
#define DMA_PTE_WRITE (1ULL << 1)

static void zero_region(uint64_t virtual_base, uint64_t size) {
    volatile uint8_t *bytes = (volatile uint8_t *)(uintptr_t)virtual_base;
    for (uint64_t i = 0; i < size; ++i) bytes[i] = 0;
}

bool larativa_dma_region_allocate(const char *tag, uint64_t page_count,
                                  uint64_t alignment_pages, uint64_t dma_address_mask,
                                  bool iommu_present, larativa_dma_region_t *out_region) {
    if (!out_region || page_count == 0 || page_count > 4096u || alignment_pages == 0 ||
        (alignment_pages & (alignment_pages - 1u)) != 0 || dma_address_mask < DMA_PAGE_SIZE - 1u)
        return false;
    *out_region = (larativa_dma_region_t){0};
    if (iommu_present) return false; /* No IOMMU translation domains are implemented yet. */
    if (page_count > UINT64_MAX / DMA_PAGE_SIZE) return false;
    uint64_t size = page_count * DMA_PAGE_SIZE;
    uint64_t physical = larativa_phys_alloc_pages(page_count, alignment_pages, tag, false);
    if (!physical || physical > dma_address_mask || size - 1u > dma_address_mask - physical) {
        if (physical) (void)larativa_phys_free_pages(physical, page_count);
        return false;
    }
    /* This kernel uses identity access for physical memory; verify every page before DMA. */
    for (uint64_t offset = 0; offset < size; offset += DMA_PAGE_SIZE) {
        uint64_t mapped = 0, flags = 0;
        if (!larativa_vmm_translate(physical + offset, &mapped, &flags) ||
            mapped != physical + offset || !(flags & DMA_PTE_WRITE)) {
            (void)larativa_phys_free_pages(physical, page_count);
            return false;
        }
    }
    zero_region(physical, size);
    out_region->virtual_base = physical;
    out_region->physical_base = physical;
    out_region->size_bytes = size;
    out_region->page_count = page_count;
    out_region->active = true;
    return true;
}

bool larativa_dma_region_release(larativa_dma_region_t *region) {
    if (!region || !region->active || !region->physical_base || !region->page_count) return false;
    if (!larativa_phys_free_pages(region->physical_base, region->page_count)) return false;
    *region = (larativa_dma_region_t){0};
    return true;
}
