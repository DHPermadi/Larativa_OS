#ifndef LARATIVA_PCI_H
#define LARATIVA_PCI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../../firmware/acpi.h"

#define LARATIVA_PCI_MAX_DEVICES 512u

typedef struct {
    uint16_t segment;
    uint8_t bus;
    uint8_t device;
    uint8_t function;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t revision;
    uint8_t prog_if;
    uint8_t subclass;
    uint8_t class_code;
    uint8_t header_type;
    uint8_t interrupt_line;
    uint8_t interrupt_pin;
    uint8_t mcfg_region_index;
    bool pcie_capable;
    uint64_t bars[6];
} larativa_pci_device_t;

bool larativa_pci_init(const larativa_acpi_info_t *acpi);
uint32_t larativa_pci_device_count(void);
const larativa_pci_device_t *larativa_pci_get_device(uint32_t index);
const larativa_pci_device_t *larativa_pci_find_class(uint8_t class_code,
                                                      uint8_t subclass,
                                                      uint8_t prog_if);
uint32_t larativa_pci_read_config32(const larativa_pci_device_t *device, uint16_t offset);
uint16_t larativa_pci_read_config16(const larativa_pci_device_t *device, uint16_t offset);
bool larativa_pci_write_config16(const larativa_pci_device_t *device,
                                 uint16_t offset, uint16_t value);
const char *larativa_pci_class_name(uint8_t class_code, uint8_t subclass);
void larativa_pci_dump_devices(void);

#endif
