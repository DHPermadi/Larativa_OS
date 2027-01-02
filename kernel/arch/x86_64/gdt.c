#include "larativa_kernel.h"
#include "cpu.h"

#define GDT_ENTRIES 7u
#define KERNEL_STACK_SIZE 16384u
#define IST_STACK_SIZE 8192u
#define GDT_KERNEL_CODE 0x08u
#define GDT_KERNEL_DATA 0x10u
#define GDT_TSS_SELECTOR 0x28u

typedef struct LARATIVA_PACKED {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} larativa_tss64_t;

_Static_assert(offsetof(larativa_tss64_t, rsp0) == 4, "TSS RSP0 offset mismatch");
_Static_assert(offsetof(larativa_tss64_t, ist1) == 36, "TSS IST1 offset mismatch");
_Static_assert(offsetof(larativa_tss64_t, iomap_base) == 102, "TSS I/O map offset mismatch");
_Static_assert(sizeof(larativa_tss64_t) == 104, "TSS size mismatch");

typedef struct LARATIVA_PACKED {
    uint16_t limit;
    uint64_t base;
} larativa_descriptor_ptr_t;

static uint64_t g_gdt[GDT_ENTRIES] LARATIVA_ALIGNED(16);
static larativa_tss64_t g_tss LARATIVA_ALIGNED(16);
static uint8_t g_kernel_stack[KERNEL_STACK_SIZE] LARATIVA_ALIGNED(16);
static uint8_t g_double_fault_stack[IST_STACK_SIZE] LARATIVA_ALIGNED(16);
static uint8_t g_nmi_stack[IST_STACK_SIZE] LARATIVA_ALIGNED(16);
static uint8_t g_machine_check_stack[IST_STACK_SIZE] LARATIVA_ALIGNED(16);

extern void larativa_load_gdt(const larativa_descriptor_ptr_t *descriptor);
extern void larativa_load_tr(uint16_t selector);
extern void larativa_reset_fs_gs(void);

static void set_tss_descriptor(uintptr_t base, uint32_t limit) {
    uint64_t low = 0;
    low |= (uint64_t)(limit & 0xFFFFu);
    low |= ((uint64_t)(base & 0xFFFFFFu)) << 16;
    low |= 0x89ULL << 40; /* Present, DPL 0, available 64-bit TSS. */
    low |= ((uint64_t)(limit & 0xF0000u)) << 32;
    low |= ((uint64_t)(base & 0xFF000000u)) << 32;
    g_gdt[5] = low;
    g_gdt[6] = (uint64_t)(base >> 32);
}

void larativa_gdt_init(void) {
    larativa_descriptor_ptr_t gdtr;

    g_gdt[0] = 0;
    g_gdt[1] = 0x00AF9A000000FFFFULL; /* Ring 0, 64-bit code. */
    g_gdt[2] = 0x00CF92000000FFFFULL; /* Ring 0 data. */
    g_gdt[3] = 0x00CFF2000000FFFFULL; /* Ring 3 data, reserved for user mode. */
    g_gdt[4] = 0x00AFFA000000FFFFULL; /* Ring 3, 64-bit code, reserved. */

    g_tss.rsp0 = (uintptr_t)(g_kernel_stack + sizeof(g_kernel_stack));
    g_tss.rsp1 = 0;
    g_tss.rsp2 = 0;
    g_tss.ist1 = (uintptr_t)(g_double_fault_stack + sizeof(g_double_fault_stack)); /* Early-boot DF stack. */
    g_tss.ist2 = (uintptr_t)(g_nmi_stack + sizeof(g_nmi_stack));
    g_tss.ist3 = (uintptr_t)(g_machine_check_stack + sizeof(g_machine_check_stack));
    g_tss.ist4 = 0;
    g_tss.ist5 = 0;
    g_tss.ist6 = 0;
    g_tss.ist7 = 0;
    g_tss.iomap_base = (uint16_t)sizeof(g_tss); /* No I/O bitmap is exposed. */
    set_tss_descriptor((uintptr_t)&g_tss, (uint32_t)(sizeof(g_tss) - 1u));

    gdtr.limit = (uint16_t)(sizeof(g_gdt) - 1u);
    gdtr.base = (uint64_t)(uintptr_t)&g_gdt[0];

    larativa_cli();
    larativa_load_gdt(&gdtr);
    larativa_reset_fs_gs();
    larativa_load_tr((uint16_t)GDT_TSS_SELECTOR);
}

void larativa_gdt_set_rsp0(uint64_t stack_top) {
    if (stack_top != 0) g_tss.rsp0 = stack_top;
}

bool larativa_gdt_configure_exception_ists(uint64_t double_fault_top, uint64_t page_fault_top) {
    if (!double_fault_top || !page_fault_top ||
        (double_fault_top & 0xFULL) || (page_fault_top & 0xFULL)) return false;
    /* RSP0 remains scheduler-owned; NMI and Machine Check retain IST2/IST3. */
    g_tss.ist1 = double_fault_top;
    g_tss.ist4 = page_fault_top;
    g_tss.ist5 = 0;
    g_tss.ist6 = 0;
    g_tss.ist7 = 0;
    return true;
}

uint64_t larativa_gdt_ist_value(uint32_t index) {
    switch (index) {
        case 1: return g_tss.ist1;
        case 2: return g_tss.ist2;
        case 3: return g_tss.ist3;
        case 4: return g_tss.ist4;
        case 5: return g_tss.ist5;
        case 6: return g_tss.ist6;
        case 7: return g_tss.ist7;
        default: return 0;
    }
}
