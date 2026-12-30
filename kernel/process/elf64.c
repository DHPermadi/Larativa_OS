#include "elf64.h"

#define ELF_HEADER_SIZE 64u
#define ELF_PROGRAM_HEADER_SIZE 56u
#define ELF_ET_DYN 3u
#define ELF_EM_X86_64 62u
#define ELF_VERSION_CURRENT 1u
#define ELF_PT_NULL 0u
#define ELF_PT_LOAD 1u
#define ELF_PT_NOTE 4u
#define ELF_PT_PHDR 6u
#define ELF_PT_GNU_EH_FRAME 0x6474E550u
#define ELF_PT_GNU_STACK 0x6474E551u

static uint16_t read_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t read_le64(const uint8_t *p) {
    return (uint64_t)read_le32(p) | ((uint64_t)read_le32(p + 4) << 32);
}

static bool add_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (!out || a > UINT64_MAX - b) return false;
    *out = a + b;
    return true;
}

static bool align_up_page(uint64_t value, uint64_t *out) {
    if (!out || value > UINT64_MAX - (LARATIVA_ELF64_PAGE_SIZE - 1u)) return false;
    *out = (value + LARATIVA_ELF64_PAGE_SIZE - 1u) & ~(LARATIVA_ELF64_PAGE_SIZE - 1u);
    return true;
}

static bool is_power_of_two(uint64_t value) {
    return value != 0u && (value & (value - 1u)) == 0u;
}

static bool allowed_non_load_type(uint32_t type, uint32_t flags) {
    if (type == ELF_PT_NULL || type == ELF_PT_NOTE || type == ELF_PT_PHDR ||
        type == ELF_PT_GNU_EH_FRAME) return true;
    if (type == ELF_PT_GNU_STACK) return (flags & LARATIVA_ELF64_PF_X) == 0u;
    /* PT_DYNAMIC, PT_INTERP, TLS, RELRO and unknown OS/processor extensions
     * are intentionally rejected by the static PIC ET_DYN v0 loader. */
    return false;
}

bool larativa_elf64_parse_static(const uint8_t *file, uint64_t file_size,
                                 uint64_t user_region_span,
                                 larativa_elf64_plan_t *out_plan) {
    if (!file || !out_plan || file_size < ELF_HEADER_SIZE ||
        file_size > LARATIVA_ELF64_MAX_FILE_SIZE ||
        user_region_span < (8u * LARATIVA_ELF64_PAGE_SIZE) ||
        (user_region_span & (user_region_span - 1u)) != 0u) return false;

    if (file[0] != 0x7Fu || file[1] != 'E' || file[2] != 'L' || file[3] != 'F' ||
        file[4] != 2u || file[5] != 1u || file[6] != ELF_VERSION_CURRENT ||
        (file[7] != 0u && file[7] != 3u) || file[8] != 0u) return false;

    if (read_le16(file + 16u) != ELF_ET_DYN ||
        read_le16(file + 18u) != ELF_EM_X86_64 ||
        read_le32(file + 20u) != ELF_VERSION_CURRENT ||
        read_le32(file + 48u) != 0u || /* x86-64 e_flags */
        read_le16(file + 52u) != ELF_HEADER_SIZE ||
        read_le16(file + 54u) != ELF_PROGRAM_HEADER_SIZE) return false;

    uint64_t entry = read_le64(file + 24u);
    uint64_t phoff = read_le64(file + 32u);
    uint16_t phnum = read_le16(file + 56u);
    if (phnum == 0u || phnum > LARATIVA_ELF64_MAX_PROGRAM_HEADERS ||
        phoff < ELF_HEADER_SIZE || (phoff & 7u) != 0u || phoff > file_size ||
        (uint64_t)phnum > (file_size - phoff) / ELF_PROGRAM_HEADER_SIZE) return false;

    /* The first loader intentionally supports static PIC only. Reject section
     * tables advertising REL/RELA relocations, dynamic metadata or dynsym. */
    uint64_t shoff = read_le64(file + 40u);
    uint16_t shentsize = read_le16(file + 58u);
    uint16_t shnum = read_le16(file + 60u);
    uint16_t shstrndx = read_le16(file + 62u);
    if (shnum == 0u) {
        if (shoff != 0u || shstrndx != 0u) return false; /* Extended section counts unsupported. */
    } else {
        if (shoff == 0u || shentsize != 64u || shnum > 128u || shoff > file_size ||
            (shstrndx != 0u && shstrndx >= shnum) ||
            (uint64_t)shnum > (file_size - shoff) / 64u) return false;
        for (uint16_t si = 0; si < shnum; ++si) {
            const uint8_t *section = file + shoff + ((uint64_t)si * 64u);
            uint32_t section_type = read_le32(section + 4u);
            uint64_t section_offset = read_le64(section + 24u);
            uint64_t section_size = read_le64(section + 32u);
            if (section_type == 4u || section_type == 6u || section_type == 9u ||
                section_type == 10u || section_type == 11u) return false;
            if (section_type != 8u &&
                (section_offset > file_size || section_size > file_size - section_offset)) return false;
        }
    }

    larativa_elf64_plan_t plan;
    volatile uint8_t *plan_bytes = (volatile uint8_t *)&plan;
    for (uint64_t zi = 0; zi < sizeof(plan); ++zi) plan_bytes[zi] = 0u;
    bool entry_is_executable = false;
    uint64_t stack_reserve = (LARATIVA_ELF64_STACK_PAGES +
                              LARATIVA_ELF64_STACK_GUARD_PAGES) * LARATIVA_ELF64_PAGE_SIZE;
    if (user_region_span <= stack_reserve + LARATIVA_ELF64_MIN_USER_OFFSET) return false;
    uint64_t maximum_segment_end = user_region_span - stack_reserve;

    for (uint16_t i = 0; i < phnum; ++i) {
        const uint8_t *ph = file + phoff + ((uint64_t)i * ELF_PROGRAM_HEADER_SIZE);
        uint32_t type = read_le32(ph + 0u);
        uint32_t flags = read_le32(ph + 4u);
        uint64_t offset = read_le64(ph + 8u);
        uint64_t vaddr = read_le64(ph + 16u);
        uint64_t filesz = read_le64(ph + 32u);
        uint64_t memsz = read_le64(ph + 40u);
        uint64_t align = read_le64(ph + 48u);

        if (type != ELF_PT_LOAD) {
            if (!allowed_non_load_type(type, flags)) return false;
            continue;
        }

        if (plan.segment_count >= LARATIVA_ELF64_MAX_LOAD_SEGMENTS ||
            (flags & ~(LARATIVA_ELF64_PF_R | LARATIVA_ELF64_PF_W | LARATIVA_ELF64_PF_X)) != 0u ||
            !(flags & LARATIVA_ELF64_PF_R) ||
            ((flags & LARATIVA_ELF64_PF_W) && (flags & LARATIVA_ELF64_PF_X)) ||
            memsz == 0u || filesz > memsz ||
            offset > file_size || filesz > file_size - offset) return false;

        if (align > 1u && (!is_power_of_two(align) ||
                           (vaddr & (align - 1u)) != (offset & (align - 1u)) ||
                           (LARATIVA_ELF64_LOAD_BIAS & (align - 1u)) != 0u)) return false;
        if ((vaddr & (LARATIVA_ELF64_PAGE_SIZE - 1u)) !=
            (offset & (LARATIVA_ELF64_PAGE_SIZE - 1u))) return false;

        uint64_t biased_vaddr = 0;
        if (!add_u64(LARATIVA_ELF64_LOAD_BIAS, vaddr, &biased_vaddr) ||
            biased_vaddr < LARATIVA_ELF64_MIN_USER_OFFSET) return false;
        uint64_t memory_end = 0;
        if (!add_u64(biased_vaddr, memsz, &memory_end) || memory_end > maximum_segment_end) return false;
        uint64_t page_start = biased_vaddr & ~(LARATIVA_ELF64_PAGE_SIZE - 1u);
        uint64_t page_end = 0;
        if (!align_up_page(memory_end, &page_end) || page_end <= page_start) return false;
        uint64_t page_count64 = (page_end - page_start) / LARATIVA_ELF64_PAGE_SIZE;
        if (page_count64 == 0u || page_count64 > LARATIVA_ELF64_MAX_LOAD_PAGES ||
            plan.total_page_count > LARATIVA_ELF64_MAX_LOAD_PAGES - page_count64) return false;

        /* Reject page overlap, not merely byte overlap: page permissions are
         * applied at page granularity and must never combine W with X. */
        for (uint32_t j = 0; j < plan.segment_count; ++j) {
            const larativa_elf64_load_segment_t *prior = &plan.segments[j];
            if (page_start < prior->page_end && prior->page_start < page_end) return false;
        }

        if ((flags & LARATIVA_ELF64_PF_X) && filesz != 0u &&
            entry >= vaddr && entry - vaddr < filesz) entry_is_executable = true;

        larativa_elf64_load_segment_t *segment = &plan.segments[plan.segment_count++];
        segment->file_offset = offset;
        segment->virtual_address = biased_vaddr;
        segment->file_size = filesz;
        segment->memory_size = memsz;
        segment->page_start = page_start;
        segment->page_end = page_end;
        segment->flags = flags;
        segment->page_count = (uint32_t)page_count64;
        plan.total_page_count += (uint32_t)page_count64;
    }

    uint64_t biased_entry = 0;
    if (!add_u64(LARATIVA_ELF64_LOAD_BIAS, entry, &biased_entry) ||
        plan.segment_count == 0u || plan.total_page_count == 0u || !entry_is_executable ||
        biased_entry < LARATIVA_ELF64_MIN_USER_OFFSET || biased_entry >= maximum_segment_end) return false;

    plan.entry_offset = biased_entry;
    out_plan->entry_offset = plan.entry_offset;
    out_plan->segment_count = plan.segment_count;
    out_plan->total_page_count = plan.total_page_count;
    for (uint32_t i = 0; i < plan.segment_count; ++i) {
        out_plan->segments[i].file_offset = plan.segments[i].file_offset;
        out_plan->segments[i].virtual_address = plan.segments[i].virtual_address;
        out_plan->segments[i].file_size = plan.segments[i].file_size;
        out_plan->segments[i].memory_size = plan.segments[i].memory_size;
        out_plan->segments[i].page_start = plan.segments[i].page_start;
        out_plan->segments[i].page_end = plan.segments[i].page_end;
        out_plan->segments[i].flags = plan.segments[i].flags;
        out_plan->segments[i].page_count = plan.segments[i].page_count;
    }
    return true;
}
