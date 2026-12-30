#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../kernel/mm/dma.h"

static uint64_t allocated_base;
static uint64_t allocated_pages;
static unsigned alloc_calls;
static bool fail_translation;

uint64_t larativa_phys_alloc_pages(uint64_t pages, uint64_t alignment, const char *tag, bool persistent) {
    (void)alignment; (void)tag; (void)persistent;
    ++alloc_calls;
    void *p = aligned_alloc(4096u, (size_t)pages * 4096u);
    allocated_base = (uint64_t)(uintptr_t)p; allocated_pages = pages;
    return allocated_base;
}
bool larativa_phys_free_pages(uint64_t base, uint64_t pages) {
    if (base != allocated_base || pages != allocated_pages || !base) return false;
    free((void *)(uintptr_t)base); allocated_base = 0; allocated_pages = 0; return true;
}
bool larativa_vmm_translate(uint64_t va, uint64_t *pa, uint64_t *flags) {
    if (fail_translation) return false;
    if (pa) *pa = va;
    if (flags) *flags = (1ULL << 0) | (1ULL << 1);
    return true;
}

int main(void) {
    larativa_dma_region_t region;
    assert(!larativa_dma_region_allocate("test", 1, 1, UINT64_MAX, true, &region));
    assert(alloc_calls == 0); /* IOMMU without an implemented mapping domain must fail closed. */
    assert(!larativa_dma_region_allocate("bad-align", 2, 3, UINT64_MAX, false, &region));
    assert(larativa_dma_region_allocate("test", 2, 1, UINT64_MAX, false, &region));
    assert(region.active && region.size_bytes == 8192 && region.virtual_base == region.physical_base);
    const uint8_t *bytes = (const uint8_t *)(uintptr_t)region.virtual_base;
    for (size_t i = 0; i < region.size_bytes; ++i) assert(bytes[i] == 0);
    assert(larativa_dma_region_release(&region));
    assert(!region.active && region.physical_base == 0);

    fail_translation = true;
    assert(!larativa_dma_region_allocate("bad-map", 1, 1, UINT64_MAX, false, &region));
    assert(allocated_base == 0); /* Failed validation releases the allocated pages. */
    puts("PASS: DMA contiguous allocation, page alignment, zeroing, identity mapping validation, IOMMU fail-closed and release");
    return 0;
}
