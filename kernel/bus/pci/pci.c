#include "pci.h"
#include "../../arch/x86_64/cpu.h"
#include "../../include/larativa_kernel.h"
#include "../../mm/memory.h"

#define PCI_CONFIG_ADDRESS 0xCF8u
#define PCI_CONFIG_DATA    0xCFCu
#define PCI_COMMAND_OFFSET 0x04u
#define PCI_STATUS_CAP_LIST (1u << 4)
#define PCI_HEADER_MULTIFUNCTION (1u << 7)
#define PCI_CAP_ID_PCIE 0x10u
#define PCI_ECAM_BUS_SIZE 0x100000ULL
#define PCI_ECAM_DEVICE_SIZE 0x8000ULL
#define PCI_ECAM_FUNCTION_SIZE 0x1000ULL
#define PCI_ECAM_FLAGS (LARATIVA_VM_WRITE | LARATIVA_VM_PWT | LARATIVA_VM_PCD)

static larativa_pci_device_t g_devices[LARATIVA_PCI_MAX_DEVICES];
static uint32_t g_device_count;
static larativa_acpi_mcfg_region_t g_regions[LARATIVA_ACPI_MAX_MCFG];
static uint32_t g_region_count;
static bool g_bus_mapped[LARATIVA_ACPI_MAX_MCFG][256];
static bool g_initialized;

static bool map_ecam_bus(uint32_t region_index, uint8_t bus) {
    if (region_index >= g_region_count) return false;
    if (g_bus_mapped[region_index][bus]) return true;
    const larativa_acpi_mcfg_region_t *region = &g_regions[region_index];
    if (bus < region->start_bus || bus > region->end_bus) return false;
    uint64_t physical = region->base_address +
        ((uint64_t)(bus - region->start_bus) * PCI_ECAM_BUS_SIZE);
    for (uint64_t offset = 0; offset < PCI_ECAM_BUS_SIZE; offset += LARATIVA_PAGE_SIZE) {
        uint64_t page = physical + offset;
        uint64_t existing = 0;
        if (larativa_vmm_translate(page, &existing, NULL)) {
            if ((existing & ~(LARATIVA_PAGE_SIZE - 1ULL)) != page ||
                !larativa_vmm_protect_page(page, PCI_ECAM_FLAGS)) return false;
        } else if (!larativa_vmm_map_page(page, page, PCI_ECAM_FLAGS)) {
            return false;
        }
    }
    g_bus_mapped[region_index][bus] = true;
    return true;
}

static uint32_t legacy_read32(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset) {
    uint32_t address = 0x80000000u | ((uint32_t)bus << 16) |
        ((uint32_t)device << 11) | ((uint32_t)function << 8) | (offset & 0xFCu);
    larativa_out8(0x80u, 0);
    __asm__ __volatile__("outl %0, %1" :: "a"(address), "Nd"((uint16_t)PCI_CONFIG_ADDRESS));
    uint32_t value;
    __asm__ __volatile__("inl %1, %0" : "=a"(value) : "Nd"((uint16_t)PCI_CONFIG_DATA));
    return value;
}

static void legacy_write16(uint8_t bus, uint8_t device, uint8_t function,
                           uint8_t offset, uint16_t value) {
    uint32_t address = 0x80000000u | ((uint32_t)bus << 16) |
        ((uint32_t)device << 11) | ((uint32_t)function << 8) | (offset & 0xFCu);
    __asm__ __volatile__("outl %0, %1" :: "a"(address), "Nd"((uint16_t)PCI_CONFIG_ADDRESS));
    __asm__ __volatile__("outw %0, %1" :: "a"(value), "Nd"((uint16_t)(PCI_CONFIG_DATA + (offset & 2u))));
}

static void ecam_write16(uint32_t region_index, uint8_t bus,
                         uint8_t device, uint8_t function,
                         uint16_t offset, uint16_t value) {
    if (!map_ecam_bus(region_index, bus)) return;
    const larativa_acpi_mcfg_region_t *region = &g_regions[region_index];
    uint64_t base = region->base_address +
        ((uint64_t)(bus - region->start_bus) * PCI_ECAM_BUS_SIZE) +
        ((uint64_t)device * PCI_ECAM_DEVICE_SIZE) +
        ((uint64_t)function * PCI_ECAM_FUNCTION_SIZE);
    volatile uint16_t *reg = (volatile uint16_t *)(uintptr_t)(base + offset);
    *reg = value;
    __asm__ __volatile__("mfence" ::: "memory");
}

static uint32_t ecam_read32(uint32_t region_index, uint8_t bus,
                            uint8_t device, uint8_t function, uint16_t offset) {
    if (!map_ecam_bus(region_index, bus)) return 0xFFFFFFFFu;
    const larativa_acpi_mcfg_region_t *region = &g_regions[region_index];
    uint64_t base = region->base_address +
        ((uint64_t)(bus - region->start_bus) * PCI_ECAM_BUS_SIZE) +
        ((uint64_t)device * PCI_ECAM_DEVICE_SIZE) +
        ((uint64_t)function * PCI_ECAM_FUNCTION_SIZE);
    volatile uint32_t *reg = (volatile uint32_t *)(uintptr_t)(base + (offset & 0xFFCu));
    return *reg;
}

static uint32_t cfg_read32_raw(uint16_t segment, uint8_t bus, uint8_t dev,
                               uint8_t fn, uint16_t offset, uint8_t region_index) {
    if (region_index != 0xFFu) return ecam_read32(region_index, bus, dev, fn, offset);
    if (segment != 0 || offset >= 256u) return 0xFFFFFFFFu;
    return legacy_read32(bus, dev, fn, (uint8_t)offset);
}

static uint8_t pcie_capability_present(uint16_t segment, uint8_t bus, uint8_t dev,
                                       uint8_t fn, uint8_t region_index) {
    uint32_t status_command = cfg_read32_raw(segment, bus, dev, fn, 0x04u, region_index);
    if (!(status_command & (PCI_STATUS_CAP_LIST << 16))) return 0;
    uint8_t pointer = (uint8_t)(cfg_read32_raw(segment, bus, dev, fn, 0x34u, region_index) & 0xFCu);
    for (uint32_t i = 0; i < 48u && pointer >= 0x40u; ++i) {
        uint32_t cap = cfg_read32_raw(segment, bus, dev, fn, pointer, region_index);
        uint8_t id = (uint8_t)cap;
        uint8_t next = (uint8_t)(cap >> 8);
        if (id == PCI_CAP_ID_PCIE) return 1;
        if (next == 0 || next == pointer) break;
        pointer = (uint8_t)(next & 0xFCu);
    }
    return 0;
}

static bool add_device(uint16_t segment, uint8_t bus, uint8_t dev, uint8_t fn,
                       uint8_t region_index) {
    for (uint32_t i = 0; i < g_device_count; ++i) {
        const larativa_pci_device_t *existing = &g_devices[i];
        if (existing->segment == segment && existing->bus == bus &&
            existing->device == dev && existing->function == fn) return true;
    }
    if (g_device_count >= LARATIVA_PCI_MAX_DEVICES) return false;
    uint32_t id = cfg_read32_raw(segment, bus, dev, fn, 0x00u, region_index);
    uint16_t vendor = (uint16_t)id;
    if (vendor == 0xFFFFu || vendor == 0u) return false;

    uint32_t class_data = cfg_read32_raw(segment, bus, dev, fn, 0x08u, region_index);
    uint32_t header = cfg_read32_raw(segment, bus, dev, fn, 0x0Cu, region_index);
    uint32_t interrupt = cfg_read32_raw(segment, bus, dev, fn, 0x3Cu, region_index);
    larativa_pci_device_t *out = &g_devices[g_device_count++];
    volatile uint8_t *clear = (volatile uint8_t *)out;
    for (uint32_t i = 0; i < sizeof(*out); ++i) clear[i] = 0;
    out->segment = segment;
    out->bus = bus;
    out->device = dev;
    out->function = fn;
    out->vendor_id = vendor;
    out->device_id = (uint16_t)(id >> 16);
    out->revision = (uint8_t)class_data;
    out->prog_if = (uint8_t)(class_data >> 8);
    out->subclass = (uint8_t)(class_data >> 16);
    out->class_code = (uint8_t)(class_data >> 24);
    out->header_type = (uint8_t)(header >> 16);
    out->interrupt_line = (uint8_t)interrupt;
    out->interrupt_pin = (uint8_t)(interrupt >> 8);
    out->mcfg_region_index = region_index;
    out->pcie_capable = pcie_capability_present(segment, bus, dev, fn, region_index) != 0;

    uint32_t bar_count = (out->header_type & 0x7Fu) == 1u ? 2u : 6u;
    for (uint32_t bar = 0; bar < bar_count; ++bar) {
        uint16_t offset = (uint16_t)(0x10u + bar * 4u);
        uint32_t low = cfg_read32_raw(segment, bus, dev, fn, offset, region_index);
        out->bars[bar] = low;
        if ((low & 1u) == 0u && ((low >> 1) & 3u) == 2u && bar + 1u < bar_count) {
            uint32_t high = cfg_read32_raw(segment, bus, dev, fn,
                                           (uint16_t)(offset + 4u), region_index);
            out->bars[bar] = ((uint64_t)high << 32) | (low & ~0xFULL);
            ++bar;
        } else if ((low & 1u) == 0u) {
            out->bars[bar] = low & ~0xFULL;
        } else {
            out->bars[bar] = low & ~0x3ULL;
        }
    }
    return true;
}

static void scan_ecam_region(uint32_t region_index) {
    const larativa_acpi_mcfg_region_t *region = &g_regions[region_index];
    for (uint16_t bus_value = region->start_bus; bus_value <= region->end_bus; ++bus_value) {
        uint8_t bus = (uint8_t)bus_value;
        if (!map_ecam_bus(region_index, bus)) {
            larativa_serial_write("[PCI] Could not map an ECAM bus; remaining bus scan skipped.\n");
            break;
        }
        for (uint8_t dev = 0; dev < 32u; ++dev) {
            uint32_t id0 = ecam_read32(region_index, bus, dev, 0, 0);
            if ((uint16_t)id0 == 0xFFFFu || (uint16_t)id0 == 0u) continue;
            (void)add_device(region->segment_group, bus, dev, 0, (uint8_t)region_index);
            uint32_t hdr = ecam_read32(region_index, bus, dev, 0, 0x0Cu);
            if (((hdr >> 16) & PCI_HEADER_MULTIFUNCTION) != 0) {
                for (uint8_t fn = 1; fn < 8u; ++fn) {
                    uint32_t id = ecam_read32(region_index, bus, dev, fn, 0);
                    if ((uint16_t)id != 0xFFFFu && (uint16_t)id != 0u)
                        (void)add_device(region->segment_group, bus, dev, fn, (uint8_t)region_index);
                }
            }
        }
    }
}

static bool g_legacy_bus_seen[256];
static void scan_legacy_bus(uint8_t bus, uint32_t depth) {
    if (depth > 32u || g_legacy_bus_seen[bus]) return;
    g_legacy_bus_seen[bus] = true;
    for (uint8_t dev = 0; dev < 32u; ++dev) {
        uint32_t id = legacy_read32(bus, dev, 0, 0);
        if ((uint16_t)id == 0xFFFFu || (uint16_t)id == 0u) continue;
        (void)add_device(0, bus, dev, 0, 0xFFu);
        uint32_t hdr = legacy_read32(bus, dev, 0, 0x0Cu);
        uint8_t functions = ((hdr >> 16) & PCI_HEADER_MULTIFUNCTION) ? 8u : 1u;
        for (uint8_t fn = 1; fn < functions; ++fn) {
            uint32_t fid = legacy_read32(bus, dev, fn, 0);
            if ((uint16_t)fid != 0xFFFFu && (uint16_t)fid != 0u)
                (void)add_device(0, bus, dev, fn, 0xFFu);
        }
        uint32_t class_register = legacy_read32(bus, dev, 0, 0x08u);
        uint32_t class_code = class_register >> 24;
        uint32_t subclass = (class_register >> 16) & 0xFFu;
        if (class_code == 0x06u && subclass == 0x04u) {
            uint32_t buses = legacy_read32(bus, dev, 0, 0x18u);
            uint8_t secondary = (uint8_t)(buses >> 8);
            if (secondary != 0 && secondary != bus) scan_legacy_bus(secondary, depth + 1u);
        }
    }
}

bool larativa_pci_init(const larativa_acpi_info_t *acpi) {
    g_device_count = 0;
    g_region_count = 0;
    for (uint32_t i = 0; i < LARATIVA_ACPI_MAX_MCFG; ++i)
        for (uint32_t b = 0; b < 256u; ++b) g_bus_mapped[i][b] = false;
    for (uint32_t b = 0; b < 256u; ++b) g_legacy_bus_seen[b] = false;

    if (acpi && acpi->has_mcfg) {
        g_region_count = acpi->mcfg_count;
        if (g_region_count > LARATIVA_ACPI_MAX_MCFG) g_region_count = LARATIVA_ACPI_MAX_MCFG;
        for (uint32_t i = 0; i < g_region_count; ++i) g_regions[i] = acpi->mcfg[i];
        for (uint32_t i = 0; i < g_region_count; ++i) scan_ecam_region(i);
    }

    /* Legacy mechanism 1 supplements ECAM and follows PCI-to-PCI bridge secondary buses. */
    scan_legacy_bus(0, 0);
    g_initialized = true;
    larativa_serial_write("[PCI] Enumerated devices: ");
    larativa_serial_write_u64(g_device_count);
    larativa_serial_write(g_region_count ? " (PCIe ECAM/MCFG available)\n" : " (legacy config mechanism 1)\n");
    return true;
}

uint32_t larativa_pci_device_count(void) { return g_initialized ? g_device_count : 0; }
const larativa_pci_device_t *larativa_pci_get_device(uint32_t index) {
    return g_initialized && index < g_device_count ? &g_devices[index] : NULL;
}
const larativa_pci_device_t *larativa_pci_find_class(uint8_t class_code,
                                                      uint8_t subclass,
                                                      uint8_t prog_if) {
    for (uint32_t i = 0; i < larativa_pci_device_count(); ++i) {
        const larativa_pci_device_t *device = &g_devices[i];
        if (device->class_code == class_code && device->subclass == subclass &&
            (prog_if == 0xFFu || device->prog_if == prog_if)) return device;
    }
    return NULL;
}

uint32_t larativa_pci_read_config32(const larativa_pci_device_t *device, uint16_t offset) {
    if (!device || (offset & 3u) || offset > (device->mcfg_region_index == 0xFFu ? 252u : 4092u))
        return 0xFFFFFFFFu;
    return cfg_read32_raw(device->segment, device->bus, device->device,
                          device->function, offset, device->mcfg_region_index);
}

uint16_t larativa_pci_read_config16(const larativa_pci_device_t *device, uint16_t offset) {
    if (!device || offset > 4094u) return 0xFFFFu;
    uint32_t value = larativa_pci_read_config32(device, (uint16_t)(offset & ~3u));
    return (uint16_t)(value >> ((offset & 2u) * 8u));
}

bool larativa_pci_write_config16(const larativa_pci_device_t *device,
                                 uint16_t offset, uint16_t value) {
    if (!device || (offset & 1u) || offset > (device->mcfg_region_index == 0xFFu ? 254u : 4094u))
        return false;
    if (device->mcfg_region_index != 0xFFu) {
        ecam_write16(device->mcfg_region_index, device->bus, device->device,
                     device->function, offset, value);
    } else {
        legacy_write16(device->bus, device->device, device->function,
                       (uint8_t)offset, value);
    }
    return larativa_pci_read_config16(device, offset) == value;
}

const char *larativa_pci_class_name(uint8_t class_code, uint8_t subclass) {
    if (class_code == 0x01u && subclass == 0x08u) return "NVMe storage controller";
    if (class_code == 0x01u && subclass == 0x06u) return "SATA storage controller";
    if (class_code == 0x02u) return "Network controller";
    if (class_code == 0x03u) return "Display controller";
    if (class_code == 0x04u) return "Multimedia controller";
    if (class_code == 0x06u && subclass == 0x04u) return "PCI-to-PCI bridge";
    if (class_code == 0x06u) return "Bridge device";
    if (class_code == 0x0Cu && subclass == 0x03u) return "USB controller";
    return "PCI device";
}

void larativa_pci_dump_devices(void) {
    larativa_serial_write("\n[PCI] Device inventory\n");
    for (uint32_t i = 0; i < larativa_pci_device_count(); ++i) {
        const larativa_pci_device_t *d = &g_devices[i];
        larativa_serial_write("  "); larativa_serial_write_u64(i);
        larativa_serial_write(" seg:bus:dev.fn="); larativa_serial_write_u64(d->segment);
        larativa_serial_write(":"); larativa_serial_write_u64(d->bus);
        larativa_serial_write(":"); larativa_serial_write_u64(d->device);
        larativa_serial_write("."); larativa_serial_write_u64(d->function);
        larativa_serial_write(" id="); larativa_serial_write_hex64(((uint64_t)d->vendor_id << 16) | d->device_id);
        larativa_serial_write(" class="); larativa_serial_write_hex64(((uint64_t)d->class_code << 16) | ((uint64_t)d->subclass << 8) | d->prog_if);
        larativa_serial_write(" "); larativa_serial_write(larativa_pci_class_name(d->class_code, d->subclass));
        if (d->pcie_capable) larativa_serial_write(" [PCIe]");
        larativa_serial_write("\n");
    }
}
