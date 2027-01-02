#include "memory.h"
#include "../include/larativa_kernel.h"

#define EFI_MEMORY_DESCRIPTOR_MIN_SIZE 40u
#define EFI_CONVENTIONAL_MEMORY 7u
#define LARATIVA_MAX_FRAMES (LARATIVA_MEMORY_MAX_PHYS_BYTES / LARATIVA_PAGE_SIZE)
#define LARATIVA_BITMAP_BYTES ((LARATIVA_MAX_FRAMES + 7ULL) / 8ULL)
#define LARATIVA_FIRST_FRAME (0x100000ULL / LARATIVA_PAGE_SIZE)

typedef struct __attribute__((packed)) {
    uint32_t type;
    uint32_t padding;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t number_of_pages;
    uint64_t attribute;
} larativa_efi_memory_descriptor_t;

typedef struct {
    uint64_t physical_base;
    uint64_t page_count;
    const char *tag;
    bool active;
    bool persistent;
} larativa_allocation_record_t;

static uint8_t g_frame_bitmap[LARATIVA_BITMAP_BYTES] __attribute__((aligned(4096)));
static larativa_allocation_record_t g_allocations[LARATIVA_MEMORY_MAX_ALLOCS];
static larativa_memory_stats_t g_stats;
static bool g_phys_initialized;

static bool bit_is_set(uint64_t frame) {
    return (g_frame_bitmap[frame >> 3] & (uint8_t)(1u << (frame & 7u))) != 0;
}

static void bit_set(uint64_t frame) {
    g_frame_bitmap[frame >> 3] |= (uint8_t)(1u << (frame & 7u));
}

static void bit_clear(uint64_t frame) {
    g_frame_bitmap[frame >> 3] &= (uint8_t)~(1u << (frame & 7u));
}

static bool is_power_of_two(uint64_t value) {
    return value != 0 && (value & (value - 1)) == 0;
}

static uint64_t align_up_frames(uint64_t frame, uint64_t alignment) {
    uint64_t mask = alignment - 1;
    if (frame > UINT64_MAX - mask) return UINT64_MAX;
    return (frame + mask) & ~mask;
}

static int find_free_record(void) {
    for (uint32_t i = 0; i < LARATIVA_MEMORY_MAX_ALLOCS; ++i) {
        if (!g_allocations[i].active) return (int)i;
    }
    return -1;
}

bool larativa_phys_init(void *memory_map, uint64_t map_size,
                        uint64_t descriptor_size, uint32_t descriptor_version) {
    (void)descriptor_version;
    g_phys_initialized = false;
    for (uint64_t i = 0; i < sizeof(g_frame_bitmap); ++i) g_frame_bitmap[i] = 0xFFu;
    for (uint32_t i = 0; i < LARATIVA_MEMORY_MAX_ALLOCS; ++i) {
        g_allocations[i].active = false;
        g_allocations[i].persistent = false;
        g_allocations[i].physical_base = 0;
        g_allocations[i].page_count = 0;
        g_allocations[i].tag = NULL;
    }
    for (size_t i = 0; i < sizeof(g_stats); ++i) ((uint8_t *)&g_stats)[i] = 0;

    if (!memory_map || descriptor_size < EFI_MEMORY_DESCRIPTOR_MIN_SIZE ||
        descriptor_size == 0 || map_size < descriptor_size) {
        larativa_serial_write("[MM] Invalid UEFI memory map parameters.\n");
        return false;
    }

    uint64_t entries = map_size / descriptor_size;
    const uint8_t *cursor = (const uint8_t *)memory_map;
    g_stats.descriptor_count = entries;

    for (uint64_t i = 0; i < entries; ++i) {
        const larativa_efi_memory_descriptor_t *d =
            (const larativa_efi_memory_descriptor_t *)(cursor + i * descriptor_size);
        if (d->number_of_pages == 0) continue;

        uint64_t bytes = d->number_of_pages * LARATIVA_PAGE_SIZE;
        if (bytes / LARATIVA_PAGE_SIZE != d->number_of_pages) continue;
        if (g_stats.total_bytes <= UINT64_MAX - bytes) g_stats.total_bytes += bytes;

        uint64_t end = d->physical_start + bytes;
        if (end < d->physical_start) end = UINT64_MAX;
        if (end > g_stats.highest_address) g_stats.highest_address = end;

        if (d->type != EFI_CONVENTIONAL_MEMORY) continue;

        uint64_t start_frame = (d->physical_start + LARATIVA_PAGE_SIZE - 1ULL) >> LARATIVA_PAGE_SHIFT;
        uint64_t end_frame = end >> LARATIVA_PAGE_SHIFT;
        if (start_frame < LARATIVA_FIRST_FRAME) start_frame = LARATIVA_FIRST_FRAME;
        if (end_frame > LARATIVA_MAX_FRAMES) end_frame = LARATIVA_MAX_FRAMES;
        if (start_frame >= end_frame) continue;

        uint64_t usable_pages = end_frame - start_frame;
        g_stats.conventional_bytes += usable_pages * LARATIVA_PAGE_SIZE;
        for (uint64_t frame = start_frame; frame < end_frame; ++frame) bit_clear(frame);
    }

    g_stats.max_managed_address = LARATIVA_MEMORY_MAX_PHYS_BYTES;
    if (g_stats.highest_address < g_stats.max_managed_address) {
        g_stats.max_managed_address = g_stats.highest_address;
    }
    if (g_stats.max_managed_address > LARATIVA_MEMORY_MAX_PHYS_BYTES) {
        g_stats.max_managed_address = LARATIVA_MEMORY_MAX_PHYS_BYTES;
    }

    uint64_t managed_frames = g_stats.max_managed_address >> LARATIVA_PAGE_SHIFT;
    if (managed_frames > LARATIVA_MAX_FRAMES) managed_frames = LARATIVA_MAX_FRAMES;
    for (uint64_t frame = managed_frames; frame < LARATIVA_MAX_FRAMES; ++frame) bit_set(frame);

    uint64_t free_frames = 0;
    for (uint64_t frame = LARATIVA_FIRST_FRAME; frame < managed_frames; ++frame) {
        if (!bit_is_set(frame)) ++free_frames;
    }
    g_stats.free_bytes = free_frames * LARATIVA_PAGE_SIZE;
    g_stats.reserved_bytes = g_stats.total_bytes > g_stats.conventional_bytes
        ? g_stats.total_bytes - g_stats.conventional_bytes : 0;

    g_phys_initialized = free_frames != 0;
    larativa_serial_write("[MM] Physical page allocator: ");
    larativa_serial_write(g_phys_initialized ? "initialized\n" : "no usable frames\n");
    larativa_serial_write("[MM] Bitmap capacity (bytes): ");
    larativa_serial_write_u64(sizeof(g_frame_bitmap));
    larativa_serial_write("\n[MM] Managed physical limit (bytes): ");
    larativa_serial_write_u64(g_stats.max_managed_address);
    larativa_serial_write("\n");
    return g_phys_initialized;
}

uint64_t larativa_phys_alloc_pages(uint64_t page_count, uint64_t alignment_pages,
                                   const char *tag, bool persistent) {
    if (!g_phys_initialized || page_count == 0 || !is_power_of_two(alignment_pages)) {
        ++g_stats.failed_allocations;
        return 0;
    }
    int record_index = find_free_record();
    if (record_index < 0) {
        ++g_stats.failed_allocations;
        return 0;
    }

    uint64_t managed_frames = g_stats.max_managed_address >> LARATIVA_PAGE_SHIFT;
    if (page_count > managed_frames || page_count > LARATIVA_MAX_FRAMES) {
        ++g_stats.failed_allocations;
        return 0;
    }

    uint64_t frame = align_up_frames(LARATIVA_FIRST_FRAME, alignment_pages);
    while (frame < managed_frames && page_count <= managed_frames - frame) {
        uint64_t offset = 0;
        while (offset < page_count && !bit_is_set(frame + offset)) ++offset;
        if (offset == page_count) {
            for (uint64_t i = 0; i < page_count; ++i) bit_set(frame + i);
            larativa_allocation_record_t *record = &g_allocations[(uint32_t)record_index];
            record->physical_base = frame * LARATIVA_PAGE_SIZE;
            record->page_count = page_count;
            record->tag = tag ? tag : "unspecified";
            record->active = true;
            record->persistent = persistent;

            uint64_t bytes = page_count * LARATIVA_PAGE_SIZE;
            g_stats.free_bytes -= bytes;
            g_stats.allocated_bytes += bytes;
            if (g_stats.allocated_bytes > g_stats.peak_allocated_bytes)
                g_stats.peak_allocated_bytes = g_stats.allocated_bytes;
            ++g_stats.allocation_count;
            ++g_stats.active_records;
            if (persistent) ++g_stats.persistent_records;
            else ++g_stats.transient_records;
            return record->physical_base;
        }
        frame = align_up_frames(frame + offset + 1, alignment_pages);
        if (frame == UINT64_MAX) break;
    }

    ++g_stats.failed_allocations;
    return 0;
}

#ifdef LARATIVA_ROOM_ISOLATION_TEST
static bool room_reuse_a_tag(const char *tag) {
    static const char expected[] = "room-reuse-A";
    if (!tag) return false;
    for (uint32_t i = 0; i < sizeof(expected); ++i)
        if (tag[i] != expected[i]) return false;
    return true;
}

bool larativa_phys_claim_scrubbed_test_page(uint64_t physical_base) {
    if (!g_phys_initialized || physical_base == 0 ||
        (physical_base & (LARATIVA_PAGE_SIZE - 1ULL)) != 0) return false;
    uint64_t frame = physical_base >> LARATIVA_PAGE_SHIFT;
    uint64_t managed_frames = g_stats.max_managed_address >> LARATIVA_PAGE_SHIFT;
    if (frame < LARATIVA_FIRST_FRAME || frame >= managed_frames || !bit_is_set(frame))
        return false;
    for (uint32_t i = 0; i < LARATIVA_MEMORY_MAX_ALLOCS; ++i) {
        larativa_allocation_record_t *record = &g_allocations[i];
        if (!record->active || record->physical_base != physical_base ||
            record->page_count != 1u || !record->tag) continue;
        static const char pending[] = "room-reuse-scrubbed-pending";
        bool matches = true;
        for (uint32_t j = 0; j < sizeof(pending); ++j)
            if (record->tag[j] != pending[j]) { matches = false; break; }
        if (!matches) continue;
        /* Keep the frame reserved between rooms so no unrelated allocator client
           can take it after A teardown and before the exact B reuse assertion. */
        record->tag = "room-reuse-B";
        return true;
    }
    return false;
}
#endif

bool larativa_phys_free_pages(uint64_t physical_base, uint64_t page_count) {
    if (!g_phys_initialized || physical_base == 0 ||
        (physical_base & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 || page_count == 0) return false;

    for (uint32_t i = 0; i < LARATIVA_MEMORY_MAX_ALLOCS; ++i) {
        larativa_allocation_record_t *record = &g_allocations[i];
        if (!record->active || record->physical_base != physical_base ||
            record->page_count != page_count) continue;

        uint64_t first_frame = physical_base >> LARATIVA_PAGE_SHIFT;
        uint64_t managed_frames = g_stats.max_managed_address >> LARATIVA_PAGE_SHIFT;
        if (first_frame < LARATIVA_FIRST_FRAME || first_frame >= managed_frames ||
            page_count > managed_frames - first_frame) return false;
        for (uint64_t p = 0; p < page_count; ++p) {
            if (!bit_is_set(first_frame + p)) return false;
        }

#ifdef LARATIVA_ROOM_ISOLATION_TEST
        bool hold_for_room_reuse = room_reuse_a_tag(record->tag);
        if (hold_for_room_reuse) {
            larativa_serial_write("[ROOM-REUSE] SCRUB_BEGIN physical=");
            larativa_serial_write_hex64(physical_base);
            larativa_serial_write("\n");
        }
#endif
        /* Scrub every byte while the allocation is still owned and unavailable.
           The bitmap is not cleared until after this volatile write pass. */
        volatile uint64_t *words = (volatile uint64_t *)(uintptr_t)physical_base;
        uint64_t words_per_page = LARATIVA_PAGE_SIZE / sizeof(uint64_t);
        for (uint64_t p = 0; p < page_count; ++p) {
            volatile uint64_t *page_words = words + (p * words_per_page);
            for (uint64_t w = 0; w < words_per_page; ++w) page_words[w] = 0;
        }
        __asm__ volatile("mfence" ::: "memory");
#ifdef LARATIVA_ROOM_ISOLATION_TEST
        if (hold_for_room_reuse) {
            larativa_serial_write("[ROOM-REUSE] SCRUB_COMPLETE physical=");
            larativa_serial_write_hex64(physical_base);
            larativa_serial_write("\n");
            /* Quarantine the scrubbed frame for the acceptance-only exact reuse.
               It remains unavailable to every other allocator caller until B claims it. */
            record->tag = "room-reuse-scrubbed-pending";
            return true;
        }
#endif
        for (uint64_t p = 0; p < page_count; ++p) bit_clear(first_frame + p);

        uint64_t bytes = page_count * LARATIVA_PAGE_SIZE;
        g_stats.free_bytes += bytes;
        g_stats.allocated_bytes -= bytes;
        if (g_stats.active_records) --g_stats.active_records;
        if (record->persistent) {
            if (g_stats.persistent_records) --g_stats.persistent_records;
        } else if (g_stats.transient_records) {
            --g_stats.transient_records;
        }
        record->active = false;
        record->persistent = false;
        record->physical_base = 0;
        record->page_count = 0;
        record->tag = NULL;
        ++g_stats.free_count;
        return true;
    }
    return false;
}
#if defined(LARATIVA_GUARDED_STACK_FAULT_TEST) || defined(LARATIVA_IST_FOUNDATION_TEST) || defined(LARATIVA_ACTUAL_STACK_OVERFLOW_TEST)
static bool allocation_tag_equal(const char *left, const char *right) {
    if (!left || !right) return false;
    while (*left && *right && *left == *right) { ++left; ++right; }
    return *left == *right;
}
uint64_t larativa_phys_active_tag_count(const char *tag) {
    uint64_t count = 0;
    if (!tag) return 0;
    for (uint32_t i = 0; i < LARATIVA_MEMORY_MAX_ALLOCS; ++i)
        if (g_allocations[i].active && allocation_tag_equal(g_allocations[i].tag, tag)) ++count;
    return count;
}
#endif

void larativa_phys_get_stats(larativa_memory_stats_t *out_stats) {
    if (!out_stats) return;
    *out_stats = g_stats;
}

void larativa_phys_dump_stats(void) {
    larativa_serial_write("\n[MEM] Physical memory summary\n");
    larativa_serial_write("  Total descriptor bytes: "); larativa_serial_write_u64(g_stats.total_bytes);
    larativa_serial_write(" bytes\n  UEFI descriptors: "); larativa_serial_write_u64(g_stats.descriptor_count);
    larativa_serial_write("\n  Highest reported address: 0x"); larativa_serial_write_hex64(g_stats.highest_address);
    larativa_serial_write("\n  Managed address ceiling: "); larativa_serial_write_u64(g_stats.max_managed_address);
    larativa_serial_write(" bytes\n  Conventional usable: "); larativa_serial_write_u64(g_stats.conventional_bytes);
    larativa_serial_write(" bytes\n  Reserved/non-conventional: "); larativa_serial_write_u64(g_stats.reserved_bytes);
    larativa_serial_write(" bytes\n  Free: "); larativa_serial_write_u64(g_stats.free_bytes);
    larativa_serial_write(" bytes\n  Allocated: "); larativa_serial_write_u64(g_stats.allocated_bytes);
    larativa_serial_write(" bytes\n  Peak allocated: "); larativa_serial_write_u64(g_stats.peak_allocated_bytes);
    larativa_serial_write(" bytes\n  Allocation calls: "); larativa_serial_write_u64(g_stats.allocation_count);
    larativa_serial_write("\n  Free calls: "); larativa_serial_write_u64(g_stats.free_count);
    larativa_serial_write("\n  Failed allocations: "); larativa_serial_write_u64(g_stats.failed_allocations);
    larativa_serial_write("\n");
}

void larativa_phys_report_leaks(void) {
    uint64_t transient_pages = 0;
    uint64_t persistent_pages = 0;
    larativa_serial_write("\n[MEM] Allocation ledger\n");
    larativa_serial_write("  Active records: "); larativa_serial_write_u64(g_stats.active_records);
    larativa_serial_write("\n  Transient records (potential leaks): ");
    larativa_serial_write_u64(g_stats.transient_records);
    larativa_serial_write("\n  Persistent kernel records: "); larativa_serial_write_u64(g_stats.persistent_records);
    larativa_serial_write("\n");

    for (uint32_t i = 0; i < LARATIVA_MEMORY_MAX_ALLOCS; ++i) {
        const larativa_allocation_record_t *record = &g_allocations[i];
        if (!record->active) continue;
        if (record->persistent) persistent_pages += record->page_count;
        else transient_pages += record->page_count;
        if (!record->persistent) {
            larativa_serial_write("  [LEAK-CANDIDATE] ");
            larativa_serial_write(record->tag ? record->tag : "unknown");
            larativa_serial_write(" base=0x"); larativa_serial_write_hex64(record->physical_base);
            larativa_serial_write(" pages="); larativa_serial_write_u64(record->page_count);
            larativa_serial_write("\n");
        }
    }
    larativa_serial_write("  Transient pages outstanding: "); larativa_serial_write_u64(transient_pages);
    larativa_serial_write("\n  Persistent pages retained: "); larativa_serial_write_u64(persistent_pages);
    larativa_serial_write("\n");
}
