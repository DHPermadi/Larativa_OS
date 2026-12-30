#include "memory.h"
#include "../include/larativa_kernel.h"

#define PE_DOS_MAGIC 0x5A4Du
#define PE_NT_MAGIC 0x00004550u
#define PE32_PLUS_MAGIC 0x020Bu
#define PE_SECTION_HEADER_SIZE 40u
#define PE_SCN_MEM_EXECUTE 0x20000000u
#define PE_SCN_MEM_WRITE   0x80000000u

static uint16_t read_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool add_overflow_u64(uint64_t a, uint64_t b, uint64_t *out) {
    *out = a + b;
    return *out < a;
}

bool larativa_memory_protect_kernel_image(void *image_base, uint64_t image_size) {
    if (!image_base || image_size < 512u || image_size > (1ULL << 32)) {
        larativa_serial_write("[MEMPROT] Invalid loaded-image base or size.\n");
        return false;
    }

    const uint8_t *base = (const uint8_t *)image_base;
    if (read_u16(base) != PE_DOS_MAGIC) {
        larativa_serial_write("[MEMPROT] DOS MZ header not found.\n");
        return false;
    }
    uint32_t nt_offset = read_u32(base + 0x3Cu);
    if ((uint64_t)nt_offset > image_size - 24u || read_u32(base + nt_offset) != PE_NT_MAGIC) {
        larativa_serial_write("[MEMPROT] PE signature is invalid or outside image.\n");
        return false;
    }

    const uint8_t *file_header = base + nt_offset + 4u;
    uint16_t section_count = read_u16(file_header + 2u);
    uint16_t optional_size = read_u16(file_header + 16u);
    const uint8_t *optional = file_header + 20u;
    if (section_count == 0 || section_count > 96u || optional_size < 40u ||
        (uint64_t)(optional - base) + optional_size > image_size ||
        read_u16(optional) != PE32_PLUS_MAGIC) {
        larativa_serial_write("[MEMPROT] PE32+ optional header/section count is invalid.\n");
        return false;
    }

    uint32_t section_alignment = read_u32(optional + 32u);
    if (section_alignment < LARATIVA_PAGE_SIZE ||
        (section_alignment & (section_alignment - 1u)) != 0) {
        larativa_serial_write("[MEMPROT] PE section alignment is incompatible with 4 KiB pages.\n");
        return false;
    }

    const uint8_t *section_table = optional + optional_size;
    uint64_t section_table_offset = (uint64_t)(section_table - base);
    uint64_t table_bytes = (uint64_t)section_count * PE_SECTION_HEADER_SIZE;
    if (section_table_offset > image_size || table_bytes > image_size - section_table_offset) {
        larativa_serial_write("[MEMPROT] PE section table exceeds loaded image.\n");
        return false;
    }

    uint64_t image_base_address = (uint64_t)(uintptr_t)image_base;
    uint64_t protected_sections = 0;
    larativa_serial_write("[MEMPROT] Applying kernel PE section page permissions...\n");

    for (uint16_t i = 0; i < section_count; ++i) {
        const uint8_t *section = section_table + ((uint64_t)i * PE_SECTION_HEADER_SIZE);
        uint32_t virtual_size = read_u32(section + 8u);
        uint32_t virtual_address = read_u32(section + 12u);
        uint32_t raw_size = read_u32(section + 16u);
        uint32_t characteristics = read_u32(section + 36u);
        uint64_t extent = virtual_size > raw_size ? virtual_size : raw_size;
        if (extent == 0) continue;
        if ((uint64_t)virtual_address > image_size || extent > image_size - virtual_address) {
            larativa_serial_write("[MEMPROT] A PE section extends outside the loaded image.\n");
            return false;
        }

        uint64_t section_virtual;
        if (add_overflow_u64(image_base_address, virtual_address, &section_virtual)) return false;
        uint64_t section_end;
        if (add_overflow_u64(section_virtual, extent, &section_end)) return false;
        uint64_t page_start = section_virtual & ~(LARATIVA_PAGE_SIZE - 1ULL);
        if (section_end > UINT64_MAX - (LARATIVA_PAGE_SIZE - 1ULL)) return false;
        uint64_t page_end = (section_end + LARATIVA_PAGE_SIZE - 1ULL) & ~(LARATIVA_PAGE_SIZE - 1ULL);
        if (page_end <= page_start) return false;
        uint64_t page_count = (page_end - page_start) / LARATIVA_PAGE_SIZE;

        uint32_t vm_flags = 0; /* Default: supervisor, read-only, non-executable. */
        bool is_writable = (characteristics & PE_SCN_MEM_WRITE) != 0;
        bool is_executable = (characteristics & PE_SCN_MEM_EXECUTE) != 0;
        if (is_writable) vm_flags |= LARATIVA_VM_WRITE;
        else if (is_executable) vm_flags |= LARATIVA_VM_EXEC;

        if (!larativa_vmm_protect_range(page_start, page_count, vm_flags)) {
            larativa_serial_write("[MEMPROT] Failed to apply protection to section: ");
            for (uint32_t c = 0; c < 8u && section[c] != 0; ++c) {
                char one[2] = {(char)section[c], 0};
                larativa_serial_write(one);
            }
            larativa_serial_write("\n");
            return false;
        }

        larativa_serial_write("[MEMPROT] Section ");
        for (uint32_t c = 0; c < 8u && section[c] != 0; ++c) {
            char one[2] = {(char)section[c], 0};
            larativa_serial_write(one);
        }
        larativa_serial_write(" -> ");
        larativa_serial_write(is_writable ? "RW/NX\n" : (is_executable ? "RO/X\n" : "RO/NX\n"));
        ++protected_sections;
    }

    if (protected_sections == 0) {
        larativa_serial_write("[MEMPROT] No loadable PE sections were protected.\n");
        return false;
    }
    larativa_serial_write("[PASS] Kernel PE sections protected: ");
    larativa_serial_write_u64(protected_sections);
    larativa_serial_write("\n");
    return true;
}
