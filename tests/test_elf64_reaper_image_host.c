#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../kernel/process/elf64.h"
#include "../kernel/process/elf_reaper_image.h"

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
    puts("PASS: quiet ELF reaper fixture parses as RX + two-page RW/BSS static PIC image.");
    return 0;
}
