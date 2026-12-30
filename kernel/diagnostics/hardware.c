#include "hardware.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/ioapic.h"
#include "../firmware/acpi.h"
#include "../bus/pci/pci.h"
#include "../drivers/storage/nvme.h"
#include "../include/larativa_kernel.h"
#include "../mm/memory.h"

static void cpu_vendor_string(char output[13]) {
    uint32_t a = 0, b = 0, c = 0, d = 0;
    larativa_cpuid(0, 0, &a, &b, &c, &d);
    (void)a;
    const uint32_t words[3] = {b, d, c};
    for (uint32_t w = 0; w < 3u; ++w) {
        for (uint32_t byte = 0; byte < 4u; ++byte)
            output[w * 4u + byte] = (char)(words[w] >> (byte * 8u));
    }
    output[12] = '\0';
}

void larativa_hardware_diagnostics_dump(void) {
    char vendor[13];
    uint32_t a = 0, b = 0, c = 0, d = 0;
    cpu_vendor_string(vendor);
    larativa_cpuid(1u, 0, &a, &b, &c, &d);

    larativa_serial_write("\n==============================================\n");
    larativa_serial_write(" LARATIVA OS | HARDWARE DIAGNOSTICS M5\n");
    larativa_serial_write("==============================================\n");
    larativa_serial_write("[CPU] Vendor: "); larativa_serial_write(vendor);
    larativa_serial_write("\n[CPU] Family/model signature: 0x"); larativa_serial_write_hex64(a);
    larativa_serial_write("\n[CPU] Initial APIC ID: "); larativa_serial_write_u64(b >> 24);
    larativa_serial_write("\n[CPU] APIC feature: "); larativa_serial_write((d & (1u << 9)) ? "yes" : "no");
    larativa_serial_write("; x2APIC feature: "); larativa_serial_write((c & (1u << 21)) ? "yes\n" : "no\n");
    larativa_serial_write("[CPU] Current local APIC mode: ");
    larativa_serial_write(larativa_lapic_uses_x2apic() ? "x2APIC\n" : "xAPIC/unknown\n");

    larativa_memory_stats_t memory;
    larativa_phys_get_stats(&memory);
    larativa_serial_write("\n[MEM] Free bytes: "); larativa_serial_write_u64(memory.free_bytes);
    larativa_serial_write("; allocated: "); larativa_serial_write_u64(memory.allocated_bytes);
    larativa_serial_write("; peak: "); larativa_serial_write_u64(memory.peak_allocated_bytes);
    const larativa_acpi_info_t *firmware = larativa_acpi_get_info();
    larativa_serial_write("\n[ACPI] IOMMU table: ");
    larativa_serial_write(firmware && firmware->has_iommu_table ? "present (DMA remapping not implemented)" : "not found");
    larativa_serial_write("\n[PCI] Devices discovered: "); larativa_serial_write_u64(larativa_pci_device_count());
    larativa_serial_write("\n[IOAPIC] Controllers: "); larativa_serial_write_u64(larativa_ioapic_count());
    larativa_serial_write("; redirection entries: "); larativa_serial_write_u64(larativa_ioapic_gsi_count());
    larativa_serial_write("\n");

    larativa_acpi_dump_info();
    larativa_pci_dump_devices();
    larativa_ioapic_dump();
    larativa_nvme_dump_info();
    larativa_phys_report_leaks();
    larativa_serial_write("[DIAG] Hardware inventory complete; interrupt routes remain masked until explicitly enabled.\n");
}
