#!/usr/bin/env python3
"""Static/source validation for LARATIVA M5 device discovery (not runtime testing)."""
from pathlib import Path
import struct

root = Path(__file__).resolve().parents[1]
boot = (root / "boot/larativa_efi.c").read_text()
kernel = (root / "kernel/kernel.c").read_text()
acpi_h = (root / "kernel/firmware/acpi.h").read_text()
acpi = (root / "kernel/firmware/acpi.c").read_text()
pci_h = (root / "kernel/bus/pci/pci.h").read_text()
pci = (root / "kernel/bus/pci/pci.c").read_text()
ioapic_h = (root / "kernel/arch/x86_64/ioapic.h").read_text()
ioapic = (root / "kernel/arch/x86_64/ioapic.c").read_text()
nvme_h = (root / "kernel/drivers/storage/nvme.h").read_text()
nvme = (root / "kernel/drivers/storage/nvme.c").read_text()
diag = (root / "kernel/diagnostics/hardware.c").read_text()
interrupts = (root / "kernel/arch/x86_64/interrupts.c").read_text()

checks = {
    "UEFI ACPI 2.0 and 1.0 GUID discovery": "0x8868E871u" in boot and "0xEB9D2D30u" in boot,
    "RSDP pointer passed through ExitBootServices handoff": "acpi_rsdp" in boot and "image_base, image_size, acpi_rsdp" in boot,
    "RSDP v1/v2 checksum validation": "checksum_valid(v1, ACPI_RSDP_V1_SIZE)" in acpi and "checksum_valid(v2, v2->length)" in acpi,
    "SDT length and checksum validation": "validate_sdt" in acpi and "checksum_valid(header, header->length)" in acpi,
    "XSDT/RSDT parsing": '"XSDT"' in acpi and '"RSDT"' in acpi and "parse_root_table" in acpi,
    "MADT IOAPIC and interrupt source override parsing": "entry->type == 1u" in acpi and "entry->type == 2u" in acpi,
    "MADT local APIC address override parsing": "entry->type == 5u" in acpi,
    "MCFG ECAM region parsing and physical-window bounds": "parse_mcfg" in acpi and "base_address" in acpi_h and "within_arch_limit" in acpi,
    "DMAR/IVRS presence detected for DMA safety gating": 'signature_is(table->signature, "DMAR")' in acpi and 'signature_is(table->signature, "IVRS")' in acpi,
    "PCIe ECAM 1 MiB bus window": "PCI_ECAM_BUS_SIZE 0x100000ULL" in pci,
    "PCIe functions read through MMIO config space": "ecam_read32" in pci and "region->segment_group" in pci,
    "Legacy PCI config mechanism 1 fallback": "0xCF8u" in pci and "0xCFCu" in pci and "scan_legacy_bus(0, 0)" in pci,
    "PCI-to-PCI bridge secondary-bus traversal": "secondary" in pci and "scan_legacy_bus(secondary" in pci,
    "PCI vendor/device and class identification": "vendor_id" in pci_h and "class_code" in pci_h and "larativa_pci_class_name" in pci,
    "PCI config access limited to valid config offsets": "offset > (device->mcfg_region_index" in pci,
    "PCI command updates use narrow 16-bit writes": "legacy_write16" in pci and "ecam_write16" in pci,
    "IOAPIC redirection entries discovered from version register": "IOAPIC_REG_VERSION" in ioapic and "redirection_count" in ioapic,
    "IOAPIC entries masked by default": "larativa_ioapic_mask_all()" in ioapic and "IOAPIC_REDIR_MASK" in ioapic,
    "ISA IRQ interrupt source overrides applied": "source_irq" in ioapic and "iso->gsi" in ioapic,
    "Interrupt vector range reserved and routed": "IOAPIC_VECTOR_MIN 0x50u" in ioapic and "larativa_lapic_eoi" in interrupts,
    "NVMe controller class code identification": "larativa_pci_find_class(NVME_CLASS, NVME_SUBCLASS, NVME_PROGIF)" in nvme,
    "NVMe admin and I/O queues": "NVME_OPC_CREATE_IO_CQ" in nvme and "NVME_OPC_CREATE_IO_SQ" in nvme,
    "NVMe Identify Controller and Namespace": "NVME_CNS_CONTROLLER" in nvme and "NVME_CNS_NAMESPACE" in nvme,
    "NVMe PRP1 in command DWORD 6-7 (QWORD slot 3)": "((uint64_t *)(void *)command)[3] = physical" in nvme,
    "NVMe driver provides a read operation": "bool larativa_nvme_read_one" in nvme and "NVME_OPC_READ" in nvme,
    "NVMe write/flush commands exist behind explicit opt-in": all(x in nvme for x in ("NVME_OPC_WRITE", "NVME_OPC_FLUSH", "larativa_nvme_set_write_enabled")) and all(x in nvme_h for x in ("larativa_nvme_write_one", "larativa_nvme_flush")),
    "NVMe namespace starts read-only and write enable is explicit": "g_info.read_only = true" in nvme and "g_info.read_only = !enabled" in nvme,
    "NVMe read validates aligned writable buffer and LBA bounds": "page_aligned_buffer" in nvme and "page_flags & (1ULL << 1)" in nvme and "lba >= g_info.namespace_blocks" in nvme,
    "NVMe refuses bus-master DMA when DMAR/IVRS is exposed": "firmware->has_iommu_table" in nvme and "Refusing bus-master DMA" in nvme,
    "Hardware diagnostics include ACPI/PCI/IOAPIC/NVMe": all(x in diag for x in ("larativa_acpi_dump_info", "larativa_pci_dump_devices", "larativa_ioapic_dump", "larativa_nvme_dump_info")),
    "Kernel initializes all M5 subsystems": all(x in kernel for x in ("larativa_acpi_init", "larativa_pci_init", "larativa_ioapic_init", "larativa_nvme_init", "larativa_hardware_diagnostics_dump")),
}
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "One or more M5 source checks failed"

binary = root / "build/BOOTX64.EFI"
assert binary.exists(), "EFI binary missing"
data = binary.read_bytes()
pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe+4] == b"PE\0\0"
coff = pe + 4
machine = struct.unpack_from("<H", data, coff)[0]
opt = coff + 20
magic = struct.unpack_from("<H", data, opt)[0]
assert machine == 0x8664 and magic == 0x20B
num_dirs = struct.unpack_from("<I", data, opt + 108)[0]
if num_dirs > 1:
    import_rva, import_size = struct.unpack_from("<II", data, opt + 108 + 4 + 8)
    assert import_rva == 0 and import_size == 0, "Unexpected external import directory"
print(f"PASS: EFI is AMD64 PE32+ with no external import directory ({len(data):,} bytes)")
print("NOTE: Static validation only. ACPI table access, PCI MMIO, interrupt routing and NVMe DMA still require UEFI VM/physical hardware testing.")
