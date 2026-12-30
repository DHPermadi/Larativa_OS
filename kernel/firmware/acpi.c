#include "acpi.h"
#include "../include/larativa_kernel.h"
#include "acpi_pm_timer_contract.h"

#define ACPI_MAX_TABLE_BYTES (1024u * 1024u)
#define ACPI_RSDP_V1_SIZE 20u
#define ACPI_RSDP_V2_MIN_SIZE 36u
#define ACPI_MADT_HEADER_SIZE 44u
#define ACPI_MCFG_HEADER_SIZE 44u

typedef struct __attribute__((packed)) {
    char signature[8];
    uint8_t checksum;
    char oem_id[6];
    uint8_t revision;
    uint32_t rsdt_address;
} acpi_rsdp_v1_t;

typedef struct __attribute__((packed)) {
    acpi_rsdp_v1_t v1;
    uint32_t length;
    uint64_t xsdt_address;
    uint8_t extended_checksum;
    uint8_t reserved[3];
} acpi_rsdp_v2_t;

typedef struct __attribute__((packed)) {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} acpi_sdt_header_t;

typedef struct __attribute__((packed)) {
    acpi_sdt_header_t header;
    uint32_t local_apic_address;
    uint32_t flags;
} acpi_madt_t;

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint8_t length;
} acpi_subtable_header_t;

typedef struct __attribute__((packed)) {
    acpi_subtable_header_t header;
    uint8_t ioapic_id;
    uint8_t reserved;
    uint32_t address;
    uint32_t gsi_base;
} acpi_madt_ioapic_t;

typedef struct __attribute__((packed)) {
    acpi_subtable_header_t header;
    uint8_t bus;
    uint8_t source;
    uint32_t gsi;
    uint16_t flags;
} acpi_madt_iso_t;

typedef struct __attribute__((packed)) {
    acpi_subtable_header_t header;
    uint16_t reserved;
    uint64_t address;
} acpi_madt_lapic_override_t;

typedef struct __attribute__((packed)) {
    acpi_sdt_header_t header;
    uint8_t reserved[8];
} acpi_mcfg_t;

typedef struct __attribute__((packed)) {
    uint64_t base_address;
    uint16_t segment_group;
    uint8_t start_bus;
    uint8_t end_bus;
    uint32_t reserved;
} acpi_mcfg_entry_t;

static larativa_acpi_info_t g_acpi;
static bool validate_sdt(const acpi_sdt_header_t *header);

static void set_pm_timer(uint64_t address, uint8_t width, uint8_t address_space) {
    /* The current clock backend supports ACPI System-I/O PM timer blocks only. */
    if (address_space != 1u || address == 0u || address > 0xFFFCu ||
        (width != 24u && width != 32u)) return;
    g_acpi.pm_timer_port = (uint16_t)address;
    g_acpi.pm_timer_width = width;
    g_acpi.has_pm_timer = true;
}

static void parse_fadt(const acpi_sdt_header_t *header) {
    if (!validate_sdt(header)) return;
    uint16_t port = 0;
    uint8_t width = 0;
    if (larativa_acpi_pm_timer_decode_fadt((const uint8_t *)header,
                                            header->length, &port, &width)) {
        set_pm_timer(port, width, 1u);
    }
}

static bool checksum_valid(const void *buffer, uint32_t length) {
    if (!buffer || length == 0 || length > ACPI_MAX_TABLE_BYTES) return false;
    const uint8_t *bytes = (const uint8_t *)buffer;
    uint8_t sum = 0;
    for (uint32_t i = 0; i < length; ++i) sum = (uint8_t)(sum + bytes[i]);
    return sum == 0;
}

static bool signature_is(const char signature[4], const char expected[4]) {
    return signature[0] == expected[0] && signature[1] == expected[1] &&
           signature[2] == expected[2] && signature[3] == expected[3];
}

static bool validate_sdt(const acpi_sdt_header_t *header) {
    if (!header || header->length < sizeof(*header) || header->length > ACPI_MAX_TABLE_BYTES)
        return false;
    return checksum_valid(header, header->length);
}

static void parse_madt(const acpi_sdt_header_t *header) {
    if (!validate_sdt(header) || header->length < ACPI_MADT_HEADER_SIZE) return;
    const acpi_madt_t *madt = (const acpi_madt_t *)header;
    g_acpi.lapic_address = madt->local_apic_address;
    g_acpi.madt_flags = madt->flags;
    g_acpi.has_madt = true;

    uint32_t offset = ACPI_MADT_HEADER_SIZE;
    while (offset + sizeof(acpi_subtable_header_t) <= header->length) {
        const acpi_subtable_header_t *entry =
            (const acpi_subtable_header_t *)((const uint8_t *)header + offset);
        if (entry->length < sizeof(*entry) || offset + entry->length > header->length) break;

        if (entry->type == 1u && entry->length >= sizeof(acpi_madt_ioapic_t) &&
            g_acpi.ioapic_count < LARATIVA_ACPI_MAX_IOAPICS) {
            const acpi_madt_ioapic_t *io = (const acpi_madt_ioapic_t *)entry;
            larativa_acpi_ioapic_t *out = &g_acpi.ioapics[g_acpi.ioapic_count++];
            out->id = io->ioapic_id;
            out->address = io->address;
            out->gsi_base = io->gsi_base;
        } else if (entry->type == 2u && entry->length >= sizeof(acpi_madt_iso_t) &&
                   g_acpi.iso_count < LARATIVA_ACPI_MAX_ISO) {
            const acpi_madt_iso_t *iso = (const acpi_madt_iso_t *)entry;
            larativa_acpi_iso_t *out = &g_acpi.isos[g_acpi.iso_count++];
            out->bus = iso->bus;
            out->source_irq = iso->source;
            out->gsi = iso->gsi;
            out->flags = iso->flags;
        } else if (entry->type == 5u && entry->length >= sizeof(acpi_madt_lapic_override_t)) {
            const acpi_madt_lapic_override_t *override = (const acpi_madt_lapic_override_t *)entry;
            g_acpi.lapic_address = override->address;
        }
        offset += entry->length;
    }
}

static void parse_mcfg(const acpi_sdt_header_t *header) {
    if (!validate_sdt(header) || header->length < ACPI_MCFG_HEADER_SIZE) return;
    const uint8_t *cursor = (const uint8_t *)header + ACPI_MCFG_HEADER_SIZE;
    uint32_t remaining = header->length - ACPI_MCFG_HEADER_SIZE;
    while (remaining >= sizeof(acpi_mcfg_entry_t) && g_acpi.mcfg_count < LARATIVA_ACPI_MAX_MCFG) {
        const acpi_mcfg_entry_t *entry = (const acpi_mcfg_entry_t *)cursor;
        uint64_t bus_count = entry->end_bus >= entry->start_bus
            ? (uint64_t)entry->end_bus - entry->start_bus + 1u : 0u;
        uint64_t window_bytes = bus_count << 20;
        bool aligned = (entry->base_address & ((1ULL << 20) - 1ULL)) == 0;
        bool no_overflow = entry->base_address <= UINT64_MAX - window_bytes;
        bool within_arch_limit = no_overflow && entry->base_address + window_bytes <= (1ULL << 52);
        if (entry->base_address != 0 && bus_count != 0 && aligned && no_overflow && within_arch_limit) {
            larativa_acpi_mcfg_region_t *out = &g_acpi.mcfg[g_acpi.mcfg_count++];
            out->base_address = entry->base_address;
            out->segment_group = entry->segment_group;
            out->start_bus = entry->start_bus;
            out->end_bus = entry->end_bus;
        }
        cursor += sizeof(*entry);
        remaining -= sizeof(*entry);
    }
    g_acpi.has_mcfg = g_acpi.mcfg_count != 0;
}

static void parse_root_table(const acpi_sdt_header_t *root, bool xsdt) {
    if (!validate_sdt(root)) return;
    uint32_t entry_size = xsdt ? 8u : 4u;
    if (root->length < sizeof(*root)) return;
    uint32_t payload = root->length - (uint32_t)sizeof(*root);
    uint32_t entries = payload / entry_size;
    const uint8_t *cursor = (const uint8_t *)root + sizeof(*root);
    for (uint32_t i = 0; i < entries; ++i) {
        uint64_t address = 0;
        if (xsdt) address = *(const uint64_t *)(const void *)(cursor + i * entry_size);
        else address = *(const uint32_t *)(const void *)(cursor + i * entry_size);
        if (!address) continue;
        const acpi_sdt_header_t *table = (const acpi_sdt_header_t *)(uintptr_t)address;
        if (!validate_sdt(table)) continue;
        ++g_acpi.table_count;
        if (signature_is(table->signature, "APIC")) parse_madt(table);
        else if (signature_is(table->signature, "MCFG")) parse_mcfg(table);
        else if (signature_is(table->signature, "FACP")) parse_fadt(table);
        else if (signature_is(table->signature, "DMAR") || signature_is(table->signature, "IVRS"))
            g_acpi.has_iommu_table = true;
    }
}

bool larativa_acpi_init(const void *rsdp_pointer) {
    volatile uint8_t *clear = (volatile uint8_t *)&g_acpi;
    for (uint32_t i = 0; i < sizeof(g_acpi); ++i) clear[i] = 0;
    if (!rsdp_pointer) {
        larativa_serial_write("[ACPI] UEFI did not expose an ACPI RSDP pointer.\n");
        return false;
    }

    const acpi_rsdp_v1_t *v1 = (const acpi_rsdp_v1_t *)rsdp_pointer;
    if (v1->signature[0] != 'R' || v1->signature[1] != 'S' || v1->signature[2] != 'D' ||
        v1->signature[3] != ' ' || v1->signature[4] != 'P' || v1->signature[5] != 'T' ||
        v1->signature[6] != 'R' || v1->signature[7] != ' ') {
        larativa_serial_write("[ACPI] RSDP signature is invalid.\n");
        return false;
    }
    if (!checksum_valid(v1, ACPI_RSDP_V1_SIZE)) {
        larativa_serial_write("[ACPI] RSDP v1 checksum failed.\n");
        return false;
    }

    g_acpi.valid_rsdp = true;
    g_acpi.rsdp_address = (uint64_t)(uintptr_t)rsdp_pointer;
    g_acpi.rsdp_revision = v1->revision;
    uint64_t root_address = v1->rsdt_address;
    bool use_xsdt = false;

    if (v1->revision >= 2u) {
        const acpi_rsdp_v2_t *v2 = (const acpi_rsdp_v2_t *)rsdp_pointer;
        if (v2->length < ACPI_RSDP_V2_MIN_SIZE || v2->length > 4096u ||
            !checksum_valid(v2, v2->length)) {
            larativa_serial_write("[ACPI] Extended RSDP checksum/length invalid; falling back to RSDT.\n");
        } else if (v2->xsdt_address != 0) {
            root_address = v2->xsdt_address;
        }
    }

    if (!root_address) {
        larativa_serial_write("[ACPI] No valid XSDT/RSDT root address.\n");
        return false;
    }
    const acpi_sdt_header_t *root = (const acpi_sdt_header_t *)(uintptr_t)root_address;
    if (!validate_sdt(root) || !(signature_is(root->signature, "RSDT") || signature_is(root->signature, "XSDT"))) {
        larativa_serial_write("[ACPI] Root system description table is invalid.\n");
        return false;
    }
    use_xsdt = signature_is(root->signature, "XSDT");
    parse_root_table(root, use_xsdt);
    g_acpi.initialized = true;

    larativa_serial_write("[ACPI] RSDP validated; root table: ");
    larativa_serial_write(use_xsdt ? "XSDT\n" : "RSDT\n");
    larativa_serial_write("[ACPI] Valid root entries: ");
    larativa_serial_write_u64(g_acpi.table_count);
    larativa_serial_write("; MADT: ");
    larativa_serial_write(g_acpi.has_madt ? "yes" : "no");
    larativa_serial_write("; MCFG: ");
    larativa_serial_write(g_acpi.has_mcfg ? "yes\n" : "no\n");
    if (g_acpi.has_pm_timer) {
        larativa_serial_write("[ACPI] PM timer: System-I/O port ");
        larativa_serial_write_hex64(g_acpi.pm_timer_port);
        larativa_serial_write("; width=");
        larativa_serial_write_u64(g_acpi.pm_timer_width);
        larativa_serial_write(" bits.\n");
    } else {
        larativa_serial_write("[ACPI] No supported System-I/O PM timer was found in FADT.\n");
    }
    return true;
}

const larativa_acpi_info_t *larativa_acpi_get_info(void) { return &g_acpi; }

void larativa_acpi_dump_info(void) {
    larativa_serial_write("\n[ACPI] Firmware topology summary\n");
    larativa_serial_write("  RSDP revision: "); larativa_serial_write_u64(g_acpi.rsdp_revision);
    larativa_serial_write("\n  RSDP pointer: 0x"); larativa_serial_write_hex64(g_acpi.rsdp_address);
    larativa_serial_write("\n  Valid SDT entries: "); larativa_serial_write_u64(g_acpi.table_count);
    larativa_serial_write("\n  Local APIC physical address: 0x"); larativa_serial_write_hex64(g_acpi.lapic_address);
    larativa_serial_write("\n  I/O APIC count: "); larativa_serial_write_u64(g_acpi.ioapic_count);
    larativa_serial_write("\n  Interrupt source overrides: "); larativa_serial_write_u64(g_acpi.iso_count);
    larativa_serial_write("\n  PCIe MCFG regions: "); larativa_serial_write_u64(g_acpi.mcfg_count);
    larativa_serial_write("\n  IOMMU firmware table: "); larativa_serial_write(g_acpi.has_iommu_table ? "present\n" : "not found\n");
    for (uint32_t i = 0; i < g_acpi.ioapic_count; ++i) {
        const larativa_acpi_ioapic_t *io = &g_acpi.ioapics[i];
        larativa_serial_write("  IOAPIC id="); larativa_serial_write_u64(io->id);
        larativa_serial_write(" mmio=0x"); larativa_serial_write_hex64(io->address);
        larativa_serial_write(" gsi-base="); larativa_serial_write_u64(io->gsi_base);
        larativa_serial_write("\n");
    }
    for (uint32_t i = 0; i < g_acpi.mcfg_count; ++i) {
        const larativa_acpi_mcfg_region_t *region = &g_acpi.mcfg[i];
        larativa_serial_write("  MCFG segment="); larativa_serial_write_u64(region->segment_group);
        larativa_serial_write(" bus="); larativa_serial_write_u64(region->start_bus);
        larativa_serial_write(".."); larativa_serial_write_u64(region->end_bus);
        larativa_serial_write(" base=0x"); larativa_serial_write_hex64(region->base_address);
        larativa_serial_write("\n");
    }
}
