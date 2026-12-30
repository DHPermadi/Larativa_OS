#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../kernel/process/elf64.h"
#include "../kernel/process/elf_smoke_image.h"

int main(void) {
    larativa_elf64_plan_t plan;
    assert(larativa_elf_smoke_image_size == 0x2008u);
    assert(larativa_elf64_parse_static(larativa_elf_smoke_image,
        larativa_elf_smoke_image_size, LARATIVA_ELF64_DEFAULT_USER_SPAN, &plan));
    assert(plan.segment_count == 2u);
    assert(plan.total_page_count == 3u);
    assert(plan.entry_offset == LARATIVA_ELF64_LOAD_BIAS + 0x1000u);
    assert(plan.segments[0].flags == (LARATIVA_ELF64_PF_R | LARATIVA_ELF64_PF_X));
    assert(plan.segments[1].flags == (LARATIVA_ELF64_PF_R | LARATIVA_ELF64_PF_W));
    assert(larativa_elf_smoke_image[0x1000] == 0x48u &&
           larativa_elf_smoke_image[0x1001] == 0x83u &&
           larativa_elf_smoke_image[0x1002] == 0x3Du); /* RIP-relative BSS-zero check. */
    assert(larativa_elf_smoke_image[0x2000] == 'L' &&
           larativa_elf_smoke_image[0x2007] == '!');
    assert(larativa_elf_smoke_image[0x1100] == '[' &&
           larativa_elf_smoke_image[0x1100 + 7] == 'E');
    puts("PASS: generated ELF64 runtime fixture is valid PIC ET_DYN with RX text, RW data, two BSS pages and BSS-checking code.");
    return 0;
}
