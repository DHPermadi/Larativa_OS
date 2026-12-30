#ifndef LARATIVA_ACPI_H
#define LARATIVA_ACPI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LARATIVA_ACPI_MAX_IOAPICS 8u
#define LARATIVA_ACPI_MAX_ISO 16u
#define LARATIVA_ACPI_MAX_MCFG 16u

typedef struct {
    uint8_t id;
    uint64_t address;
    uint32_t gsi_base;
} larativa_acpi_ioapic_t;

typedef struct {
    uint8_t bus;
    uint8_t source_irq;
    uint32_t gsi;
    uint16_t flags;
} larativa_acpi_iso_t;

typedef struct {
    uint64_t base_address;
    uint16_t segment_group;
    uint8_t start_bus;
    uint8_t end_bus;
} larativa_acpi_mcfg_region_t;

typedef struct {
    bool initialized;
    bool valid_rsdp;
    bool has_madt;
    bool has_mcfg;
    bool has_iommu_table;
    bool has_pm_timer;
    uint16_t pm_timer_port;
    uint8_t pm_timer_width;
    uint8_t rsdp_revision;
    uint32_t table_count;
    uint64_t rsdp_address;
    uint64_t lapic_address;
    uint32_t madt_flags;
    uint32_t ioapic_count;
    uint32_t iso_count;
    uint32_t mcfg_count;
    larativa_acpi_ioapic_t ioapics[LARATIVA_ACPI_MAX_IOAPICS];
    larativa_acpi_iso_t isos[LARATIVA_ACPI_MAX_ISO];
    larativa_acpi_mcfg_region_t mcfg[LARATIVA_ACPI_MAX_MCFG];
} larativa_acpi_info_t;

bool larativa_acpi_init(const void *rsdp_pointer);
const larativa_acpi_info_t *larativa_acpi_get_info(void);
void larativa_acpi_dump_info(void);

#endif
