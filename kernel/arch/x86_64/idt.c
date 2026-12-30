#include "larativa_kernel.h"
#include "cpu.h"

#define IDT_ENTRIES 256u
#define IDT_INTERRUPT_GATE 0x8Eu

typedef struct LARATIVA_PACKED {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t type_attributes;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;
} larativa_idt_gate_t;

typedef struct LARATIVA_PACKED {
    uint16_t limit;
    uint64_t base;
} larativa_idtr_t;

_Static_assert(sizeof(larativa_idt_gate_t) == 16, "x86-64 IDT gate must be 16 bytes");
_Static_assert(sizeof(larativa_idtr_t) == 10, "x86-64 IDTR must be 10 bytes");

extern void *larativa_isr_stub_table[IDT_ENTRIES];
extern void larativa_load_idt(const larativa_idtr_t *descriptor);

static larativa_idt_gate_t g_idt[IDT_ENTRIES] LARATIVA_ALIGNED(16);

static void set_gate(uint8_t vector, uintptr_t handler, uint8_t ist) {
    larativa_idt_gate_t *gate = &g_idt[vector];
    gate->offset_low = (uint16_t)(handler & 0xFFFFu);
    gate->selector = 0x08u;
    gate->ist = (uint8_t)(ist & 0x07u);
    gate->type_attributes = IDT_INTERRUPT_GATE;
    gate->offset_middle = (uint16_t)((handler >> 16) & 0xFFFFu);
    gate->offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFFu);
    gate->reserved = 0;
}

void larativa_idt_init(void) {
    larativa_idtr_t idtr;
    for (uint32_t vector = 0; vector < IDT_ENTRIES; ++vector) {
        set_gate((uint8_t)vector, (uintptr_t)larativa_isr_stub_table[vector], 0);
    }

    /* Controlled syscall gate: DPL 3 permits user-mode INT 0x80 only. */
    set_gate(0x80u, (uintptr_t)larativa_isr_stub_table[0x80u], 0);
    g_idt[0x80u].type_attributes = 0xEEu; /* Present, DPL 3, 64-bit interrupt gate. */

    /* Dedicated interrupt stacks protect the most critical fault paths. */
    set_gate(2, (uintptr_t)larativa_isr_stub_table[2], 2);  /* NMI. */
    set_gate(8, (uintptr_t)larativa_isr_stub_table[8], 1);  /* Double fault. */
    set_gate(18, (uintptr_t)larativa_isr_stub_table[18], 3); /* Machine check. */

    idtr.limit = (uint16_t)(sizeof(g_idt) - 1u);
    idtr.base = (uint64_t)(uintptr_t)&g_idt[0];
    larativa_cli();
    larativa_load_idt(&idtr);
}
