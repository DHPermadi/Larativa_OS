#!/usr/bin/env python3
"""Static/source and PE-layout checks for LARATIVA memory-management M3."""
from pathlib import Path
import struct

root = Path(__file__).resolve().parents[1]
phys = (root / "kernel/mm/phys.c").read_text()
vmm = (root / "kernel/mm/vmm.c").read_text()
stack = (root / "kernel/mm/guarded_stack.c").read_text()
diag = (root / "kernel/mm/diagnostics.c").read_text()
interrupts = (root / "kernel/arch/x86_64/interrupts.c").read_text()
protect = (root / "kernel/mm/protect_image.c").read_text()
boot = (root / "boot/larativa_efi.c").read_text()
kernel = (root / "kernel/kernel.c").read_text()

checks = {
    "UEFI conventional memory only": "EFI_CONVENTIONAL_MEMORY 7u" in phys,
    "page zero / low memory reserved": "LARATIVA_FIRST_FRAME (0x100000ULL" in phys,
    "4 KiB physical bitmap allocator": "g_frame_bitmap" in phys and "LARATIVA_PAGE_SIZE" in phys,
    "contiguous page allocations": "larativa_phys_alloc_pages" in phys,
    "exact allocation free validation": "record->physical_base != physical_base" in phys and "record->page_count != page_count" in phys,
    "allocation ledger / leak candidates": "LEAK-CANDIDATE" in phys and "persistent_records" in phys,
    "PML4/PDPT/PD/PT indices": all(x in vmm for x in ("virtual_address >> 39", "virtual_address >> 30", "virtual_address >> 21", "virtual_address >> 12")),
    "1 GiB huge page splitting": "split_1g_page" in vmm,
    "2 MiB huge page splitting": "split_2m_page" in vmm,
    "map/unmap/protect APIs": all(x in vmm for x in ("larativa_vmm_map_page", "larativa_vmm_unmap_page", "larativa_vmm_protect_page")),
    "NX enable and supervisor WP handoff": "EFER_NXE" in vmm and "CR0_WP" in vmm and "larativa_vmm_enable_write_protect" in vmm,
    "inherited firmware CR0.WP is explicitly inspected and cleared": "uint64_t firmware_cr0 = larativa_read_cr0();" in vmm and "larativa_write_cr0(firmware_cr0 & ~CR0_WP);" in vmm and "Could not clear inherited firmware CR0.WP" in vmm,
    "page-table identity mappings writable before WP": "collect_page_table_tree" in vmm and "larativa_vmm_protect_page(page, LARATIVA_VM_WRITE)" in vmm,
    "WP enabled only after kernel-image hardening": kernel.index("larativa_memory_protect_kernel_image") < kernel.index("larativa_vmm_enable_write_protect") < kernel.index("larativa_memory_self_test"),
    "four-level-only guard": "CR4_LA57" in vmm,
    "skip redundant writes to inherited page-table entries": "if (updated != current) *parent_entry = updated;" in vmm,
    "two-sided unmapped guard pages": "guard_low" in stack and "guard_high" in stack and "larativa_vmm_map_range" in stack,
    "guard fault CR2 diagnosis": "larativa_guarded_stack_is_guard_address" in interrupts and "larativa_read_cr2" in interrupts,
    "UEFI Loaded Image Protocol captured": "HandleProtocol" in boot and "loaded_image->ImageBase" in boot and "loaded_image->ImageSize" in boot,
    "kernel PE section hardening": "larativa_memory_protect_kernel_image" in protect and "LARATIVA_VM_EXEC" in protect and "LARATIVA_VM_WRITE" in protect,
    "runtime memory self-tests wired": "larativa_memory_self_test" in kernel and "larativa_memory_diagnostics_dump" in kernel,
    "read-only user NX test": "!(effective_flags & (1ULL << 1))" in diag and "(effective_flags & (1ULL << 63))" in diag,
}
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "One or more memory-manager source checks failed"

binary = root / "build/BOOTX64.EFI"
assert binary.exists(), "build/BOOTX64.EFI is missing; run build.sh/build.ps1 first"
data = binary.read_bytes()
pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe_offset:pe_offset + 4] == b"PE\0\0"
num_sections = struct.unpack_from("<H", data, pe_offset + 6)[0]
optional_size = struct.unpack_from("<H", data, pe_offset + 20)[0]
optional = pe_offset + 24
magic = struct.unpack_from("<H", data, optional)[0]
assert magic == 0x20B, "EFI image is not PE32+"
section_table = optional + optional_size
sections = {}
for i in range(num_sections):
    off = section_table + i * 40
    name = data[off:off + 8].rstrip(b"\0").decode("ascii", errors="replace")
    virtual_size, virtual_address, raw_size, raw_pointer = struct.unpack_from("<IIII", data, off + 8)
    sections[name] = (virtual_size, virtual_address, raw_size, raw_pointer)
assert ".data" in sections, "Expected PE .data section with static allocator bitmap"
data_virtual_size = sections[".data"][0]
assert data_virtual_size >= 2 * 1024 * 1024, f"Expected >=2 MiB zero-init data/BSS, got {data_virtual_size}"
print(f"PASS: PE32+ EFI image contains {data_virtual_size:,} bytes of .data virtual memory (includes static bitmap/ledger)")
print("NOTE: These are source/binary-layout checks only; no UEFI/VM runtime execution was performed.")
