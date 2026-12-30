#ifndef LARATIVA_X86_64_IOAPIC_H
#define LARATIVA_X86_64_IOAPIC_H

#include <stdbool.h>
#include <stdint.h>
#include "../../firmware/acpi.h"

#define LARATIVA_IOAPIC_VECTOR_KEYBOARD 0x51u
#define LARATIVA_IOAPIC_VECTOR_MOUSE    0x5Cu

bool larativa_ioapic_init(const larativa_acpi_info_t *acpi);
bool larativa_ioapic_route_gsi(uint32_t gsi, uint8_t vector,
                               bool active_low, bool level_triggered,
                               bool masked);
bool larativa_ioapic_route_isa_irq(uint8_t irq, uint8_t vector, bool masked);
void larativa_ioapic_mask_all(void);
void larativa_ioapic_dump(void);
uint32_t larativa_ioapic_count(void);
uint32_t larativa_ioapic_gsi_count(void);

#endif
