#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../kernel/process/elf64.h"

#define FILE_SIZE 0x3000u
#define PHOFF 64u
#define PHDR_SIZE 56u
#define PT_LOAD 1u
#define PT_DYNAMIC 2u
#define PT_GNU_STACK 0x6474E551u

static void put16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p, uint32_t v) { for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(v>>(8u*i)); }
static void put64(uint8_t *p, uint64_t v) { for (unsigned i=0;i<8;i++) p[i]=(uint8_t)(v>>(8u*i)); }

static uint8_t image[FILE_SIZE];

static void set_phdr(uint8_t *p, uint32_t type, uint32_t flags, uint64_t offset,
                     uint64_t vaddr, uint64_t filesz, uint64_t memsz, uint64_t align) {
    memset(p, 0, PHDR_SIZE);
    put32(p, type); put32(p+4, flags); put64(p+8, offset); put64(p+16, vaddr);
    put64(p+24, vaddr); put64(p+32, filesz); put64(p+40, memsz); put64(p+48, align);
}

static void make_valid(void) {
    memset(image, 0, sizeof(image));
    image[0]=0x7F; image[1]='E'; image[2]='L'; image[3]='F';
    image[4]=2; image[5]=1; image[6]=1; image[7]=0;
    put16(image+16, 3); put16(image+18, 62); put32(image+20, 1);
    put64(image+24, 0x1000); put64(image+32, PHOFF);
    put16(image+52, 64); put16(image+54, PHDR_SIZE); put16(image+56, 2);
    set_phdr(image+PHOFF, PT_LOAD, 5, 0x1000, 0x1000, 16, 4096, 4096);
    set_phdr(image+PHOFF+PHDR_SIZE, PT_LOAD, 6, 0x2000, 0x3000, 8, 8192, 4096);
    for (unsigned i=0;i<16;i++) image[0x1000+i]=(uint8_t)(0x90u+i);
    for (unsigned i=0;i<8;i++) image[0x2000+i]=(uint8_t)(0xA0u+i);
}

static bool parse(void) {
    larativa_elf64_plan_t plan;
    return larativa_elf64_parse_static(image, sizeof(image),
                                        LARATIVA_ELF64_DEFAULT_USER_SPAN, &plan);
}

int main(void) {
    larativa_elf64_plan_t plan;
    make_valid();
    assert(larativa_elf64_parse_static(image, sizeof(image), LARATIVA_ELF64_DEFAULT_USER_SPAN, &plan));
    assert(plan.entry_offset == (LARATIVA_ELF64_LOAD_BIAS + 0x1000u));
    assert(plan.segment_count == 2u);
    assert(plan.total_page_count == 3u);
    assert(plan.segments[0].page_count == 1u);
    assert(plan.segments[1].page_count == 2u);
    assert(plan.segments[0].flags == (LARATIVA_ELF64_PF_R | LARATIVA_ELF64_PF_X));
    assert(plan.segments[1].flags == (LARATIVA_ELF64_PF_R | LARATIVA_ELF64_PF_W));

    make_valid(); image[0] = 0; assert(!parse());                         /* Bad magic. */
    make_valid(); image[8] = 1; assert(!parse());                        /* Unsupported ABI version. */
    make_valid(); put16(image+16, 2); assert(!parse());                  /* ET_EXEC unsupported: fixed addresses cannot be rebased safely. */
    make_valid(); put16(image+18, 3); assert(!parse());                 /* Wrong machine. */
    make_valid(); put64(image+32, UINT64_MAX-8u); assert(!parse());     /* PHDR overflow/outside file. */
    make_valid(); put16(image+54, 48); assert(!parse());                /* Wrong PHDR size. */
    make_valid(); put16(image+56, 33); assert(!parse());                /* Excess PHDR count. */
    make_valid(); put64(image+PHOFF+32, 4097); put64(image+PHOFF+40, 4096); assert(!parse()); /* filesz > memsz. */
    make_valid(); put64(image+PHOFF+8, FILE_SIZE-4); put64(image+PHOFF+32, 16); assert(!parse()); /* File OOB. */
    make_valid(); put64(image+PHOFF+16, UINT64_MAX-0x100u); put64(image+PHOFF+40, 0x400u); assert(!parse()); /* VA overflow. */
    make_valid(); put64(image+PHOFF+16, LARATIVA_ELF64_DEFAULT_USER_SPAN-0x1000u); assert(!parse()); /* Outside user slot/stack. */
    make_valid(); put32(image+PHOFF+4, 7); assert(!parse());           /* W+X. */
    make_valid(); put64(image+PHOFF+48, 3); assert(!parse());           /* Invalid alignment. */
    make_valid(); put64(image+PHOFF+48, 0x200000); assert(!parse());     /* Load-bias alignment cannot satisfy p_align. */
    make_valid(); put16(image+62, 0xFFFF); assert(!parse());              /* Invalid extended section-name index. */
    make_valid(); put64(image+40, 0x180); put16(image+58, 64); put16(image+60, 1); put16(image+62, 1); assert(!parse()); /* Out-of-range shstrndx. */
    make_valid(); put64(image+40, 0x180); put16(image+58, 64); put16(image+60, 1); put16(image+62, 0); put32(image+0x184, 4); assert(!parse()); /* SHT_RELA rejected. */
    make_valid(); put64(image+PHOFF+16, 0x3000); assert(!parse());      /* Page overlap. */
    make_valid(); put64(image+24, 0x3000); assert(!parse());            /* Entry not executable. */
    make_valid(); put32(image+PHOFF+PHDR_SIZE, PT_DYNAMIC); assert(!parse()); /* Dynamic linking. */
    make_valid(); put16(image+56, 3); set_phdr(image+PHOFF+2*PHDR_SIZE, PT_GNU_STACK, 5, 0, 0, 0, 0, 16); assert(!parse()); /* Executable stack. */
    make_valid(); assert(!larativa_elf64_parse_static(image, 100u, LARATIVA_ELF64_DEFAULT_USER_SPAN, &plan));
    assert(!larativa_elf64_parse_static(image, sizeof(image), 0u, &plan));

    puts("PASS: static PIC ELF64 ET_DYN parser validates bounds, overflow, page ownership, W^X, relocations and dynamic features.");
    return 0;
}
