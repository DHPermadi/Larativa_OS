#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../kernel/process/elf64.h"
#include "../kernel/process/elf_reaper_image.h"

static int contains_bytes(const uint8_t *haystack, uint64_t haystack_size,
                         const char *needle, uint64_t needle_size) {
    if (needle_size > haystack_size) return 0;
    for (uint64_t i = 0; i <= haystack_size - needle_size; ++i)
        if (memcmp(haystack + i, needle, (size_t)needle_size) == 0) return 1;
    return 0;
}

int main(void) {
    larativa_elf64_plan_t plan;
    assert(larativa_elf64_parse_static(larativa_elf_reaper_image,
        larativa_elf_reaper_image_size, LARATIVA_ELF64_DEFAULT_USER_SPAN, &plan));
    assert(plan.segment_count == 2u);
    assert(plan.total_page_count == 3u);
    assert(plan.segments[0].flags == (LARATIVA_ELF64_PF_R | LARATIVA_ELF64_PF_X));
    assert(plan.segments[1].flags == (LARATIVA_ELF64_PF_R | LARATIVA_ELF64_PF_W));
    assert(plan.segments[1].memory_size == 0x2000u);
    assert(plan.segments[1].file_size == 8u);
    assert(memcmp(larativa_elf_reaper_image + 0x2000, "LARAREAP", 8u) == 0);
    assert(contains_bytes(larativa_elf_reaper_image, larativa_elf_reaper_image_size,
        "[ELF-REAPER-FAIL] RX/RW/BSS verification failed.", sizeof("[ELF-REAPER-FAIL] RX/RW/BSS verification failed.") - 1u));
    /* The user fixture checks initialized RW data, both BSS pages, performs
       writes at both ends, yields, verifies preservation, and exits. */
    assert(contains_bytes(larativa_elf_reaper_image + 0x1000, 0x1000,
        "\x48\xC7\xC0\x03\x00\x00\x00\xCD\x80", 9u));
    assert(contains_bytes(larativa_elf_reaper_image + 0x1000, 0x1000,
        "\x48\xC7\xC0\x00\x00\x00\x00\xCD\x80", 9u));
    /* RX PT_LOAD file bytes must include the failure diagnostic located after
       the generated PIC check sequence; the RW segment remains two pages. */
    assert(plan.segments[0].file_size > 0x200u);
    assert(plan.segments[0].file_size < 0x1000u);
    puts("PASS: ELF reaper fixture parses as RX + two-page RW/BSS and embeds per-process initialized-data/BSS failure checks.");
    return 0;
}
