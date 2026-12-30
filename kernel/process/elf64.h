#ifndef LARATIVA_PROCESS_ELF64_H
#define LARATIVA_PROCESS_ELF64_H

#include <stdbool.h>
#include <stdint.h>

#define LARATIVA_ELF64_MAX_PROGRAM_HEADERS 32u
#define LARATIVA_ELF64_MAX_LOAD_SEGMENTS 16u
#define LARATIVA_ELF64_MAX_LOAD_PAGES 128u
#define LARATIVA_ELF64_STACK_PAGES 2u
#define LARATIVA_ELF64_STACK_GUARD_PAGES 1u
#define LARATIVA_ELF64_PAGE_SIZE 4096ULL
#define LARATIVA_ELF64_LOAD_BIAS 0x100000ULL
#define LARATIVA_ELF64_MIN_USER_OFFSET 0x10000ULL
#define LARATIVA_ELF64_DEFAULT_USER_SPAN (1ULL << 39)
#define LARATIVA_ELF64_MAX_FILE_SIZE (32ULL * 1024ULL * 1024ULL)

#define LARATIVA_ELF64_PF_X 1u
#define LARATIVA_ELF64_PF_W 2u
#define LARATIVA_ELF64_PF_R 4u

typedef struct {
    uint64_t file_offset;
    uint64_t virtual_address;
    uint64_t file_size;
    uint64_t memory_size;
    uint64_t page_start;
    uint64_t page_end;
    uint32_t flags;
    uint32_t page_count;
} larativa_elf64_load_segment_t;

typedef struct {
    uint64_t entry_offset;
    uint32_t segment_count;
    uint32_t total_page_count;
    larativa_elf64_load_segment_t segments[LARATIVA_ELF64_MAX_LOAD_SEGMENTS];
} larativa_elf64_plan_t;

/* Accepts only bounded, little-endian, x86-64 static PIC ET_DYN images. The
 * returned addresses already include the fixed load-bias and are offsets within
 * the dynamically selected user PML4 region. */
bool larativa_elf64_parse_static(const uint8_t *file, uint64_t file_size,
                                 uint64_t user_region_span,
                                 larativa_elf64_plan_t *out_plan);

#endif
