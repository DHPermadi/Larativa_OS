# M5 — ACPI, PCI/PCIe, I/O APIC, NVMe read-only, Hardware Diagnostics

## Boot handoff changes

`efi_main` searches UEFI Configuration Tables for ACPI 2.0 RSDP and falls back to ACPI 1.0. It captures the RSDP pointer before `ExitBootServices` and adds it to the kernel entry arguments. No firmware service is called after a successful `ExitBootServices`.

## ACPI parser

`kernel/firmware/acpi.c` validates:
- RSDP signature and v1 checksum.
- Extended RSDP length/checksum for revision 2+.
- SDT header length and full table checksum.
- XSDT or RSDT root entries.

It extracts MADT Local APIC address, Local APIC address override, I/O APICs, Interrupt Source Overrides, and MCFG allocations. Parser input is bounded: 1 MiB maximum SDT and 16 MCFG regions / 8 I/O APIC descriptors / 16 ISOs.

## PCI and PCI Express

`kernel/bus/pci/pci.c` supports:
- PCIe ECAM using each MCFG segment's base address and bus range.
- 1 MiB ECAM mapping per bus and 4 KiB config space per function.
- 256-bus scans for each MCFG allocation; PCI multi-function headers are honored.
- Legacy configuration mechanism 1 via CF8/CFC as a segment-0 fallback/supplement.
- Recursive secondary-bus traversal for PCI-to-PCI bridges in legacy mode.
- Vendor/device IDs, class data, header type, BARs, interrupt line/pin, and PCI Express capability-list detection.

Device inventory is capped at 512 entries. The first-pass driver does not size BAR apertures by writing all-ones to BAR registers, so it does not reprogram BARs during discovery.

## Interrupt routing

`kernel/arch/x86_64/ioapic.c` maps I/O APIC MMIO as uncached, reads the version register, and masks every redirection entry after discovery. ISA IRQ routing applies MADT polarity and trigger overrides. Destination is the bootstrap processor APIC ID and vectors are constrained to the M5 external range. All lines remain masked until an explicit route call requests otherwise.

There are no concrete keyboard/network/storage ISR routines in M5. Unhandled M5 external vectors are acknowledged through the Local APIC EOI path to prevent a permanent interrupt storm while driver interrupt handlers are still pending.

## NVMe stage

The driver matches PCI class/subclass/programming interface `01/08/02`. It checks a 64-bit memory BAR0, maps the controller register aperture uncached, enables PCI memory-space + bus-master bits, creates physically contiguous admin queues, waits for controller ready, issues Identify Controller / Identify Active Namespace List / Identify Namespace, and creates one polling I/O queue.

Read API:

```c
bool larativa_nvme_read_one(uint64_t lba, void *page_aligned_buffer);
```

The API validates the LBA range, page alignment, translation, and writable mapping. It submits only the NVM Read opcode and reads one logical block using PRP1. The buffer must be large enough for the namespace's logical block size. No NVM Write opcode or write API exists.

### NVMe safety/feature limits

- No filesystem or partition parser.
- No namespace format, sanitize, write, trim, or firmware-update commands.
- One active namespace, one I/O queue, polling only.
- One block per read; no PRP-list support.
- 512-byte to 4096-byte logical block formats only.
- No MSI/MSI-X and no IOMMU programming. If ACPI DMAR/IVRS is present, the driver refuses to enable PCI bus mastering until the IOMMU driver exists. If no such table is exposed, DMA still relies on the bootstrap identity mapping and must only be tried in an isolated VM/test machine.
- Bus mastering is enabled because NVMe uses DMA for queues and read buffers; no disk namespace writes are issued by this driver.

## Diagnostics

`kernel/diagnostics/hardware.c` serializes CPUID identity/features, RAM statistics, ACPI tables, PCI inventory, I/O APIC redirection ranges, NVMe controller/namespace state, and the physical allocation ledger.

## Validation status

- Clang 17 + LLD freestanding build: passed.
- PE32+ AMD64 EFI validation: passed; no external import directory.
- M2/M3/M4/M5 source and static checks: passed.
- Firmware runtime test: not performed; QEMU/OVMF was not available in the build environment.
