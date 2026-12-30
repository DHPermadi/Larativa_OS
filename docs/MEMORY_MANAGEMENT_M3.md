# LARATIVA OS — Memory Management M3

Date: 2026-12-26
Target: x86-64, 4-level paging, UEFI memory-map handoff, freestanding C + Assembly.

## Implemented in this milestone

### 1. Physical Page Allocator

- Parses UEFI memory descriptors using the firmware-provided descriptor stride.
- Treats only `EfiConventionalMemory` (type 7) as allocatable. All other types remain reserved, including the loaded EFI image, loader data, firmware runtime regions, ACPI regions, and MMIO.
- Permanently skips physical memory below 1 MiB, including page zero.
- Uses a 4 KiB frame bitmap with a 64 GiB managed-address ceiling (2 MiB bitmap). Memory above the ceiling is not allocated by this prototype.
- Supports contiguous page allocations and power-of-two page alignment.
- Requires exact base/count matches on free to reject partial or invalid frees.
- Tracks tags, persistent kernel allocations, transient allocations, allocation counts, high-water mark, and potential leaked allocations.

### 2. Virtual Memory Manager

- Starts from the currently active UEFI x86-64 `CR3` root. This is a bootstrap strategy; it does not yet create a fully independent kernel address space or a per-process address space.
- Implements 48-bit canonical-address checks and explicitly rejects CR4.LA57 (five-level paging) for this milestone.
- Supports page map, unmap, protect, range operations, and virtual-to-physical translation.
- Invalidates the local TLB entry with `INVLPG` after leaf changes; reloads CR3 after huge-page splits.

### 3. Page Table Manager

- Walks the four-level x86-64 hierarchy: PML4 → PDPT → PD → PT.
- Allocates and zeroes missing page-table pages through the physical allocator.
- Supports splitting inherited 1 GiB and 2 MiB huge-page mappings into lower-level tables before changing one 4 KiB page.
- Preserves key permission and cache attributes when splitting huge mappings.
- Uses a physical-address field mask supporting up to 52-bit x86-64 physical addresses; allocation itself is capped at 64 GiB.

### 4. Memory Protection

- Enables supervisor write protection using CR0.WP.
- Detects CPU NX support through CPUID and enables EFER.NXE when available.
- Page flags support supervisor/user, read-only/read-write, executable/non-executable, and basic PWT/PCD cache attributes.
- Non-executable mappings require NX support; the manager fails closed rather than silently claiming NX protection on CPUs without it.
- The UEFI loader retrieves the standard Loaded Image Protocol and passes the loaded image base/size to the kernel. Compile-time offset assertions protect the boot-services and Loaded Image ABI layout.
- The kernel validates the PE32+ headers/section table and applies page permissions to each loaded kernel image section: executable non-writable sections become RO+X, writable sections become RW+NX, and other sections become RO+NX.
- Includes a self-test for a user-accessible, writable, NX mapping followed by read-only, user, NX protection.
- These protections currently cover the loaded kernel EFI image. User-app image mapping, isolated per-process CR3 roots, process switching, and ring-3 execution are not implemented yet.

### 5. Guard Pages

- Reserves a high-half virtual stack arena.
- Allocates stack backing pages and maps them between two deliberately unmapped 4 KiB guard pages (low and high guards).
- Provides create, verify, and destroy operations.
- Registers active guard ranges. A page-fault diagnostic reads CR2 and labels a fault landing inside a registered guard page as a likely stack overflow/underflow.
- The current smoke test verifies that both guard pages are unmapped and that the stack pages translate. It does not deliberately trigger a guard fault or switch the live kernel RSP to this stack yet.

### 6. Memory Diagnostics

- Reports UEFI descriptor count, highest reported address, managed ceiling, conventional/reserved/free/allocated bytes, and allocation high-water mark.
- Reports persistent kernel allocations separately from transient allocations.
- Lists active transient allocations as leak candidates.
- Runtime self-tests are encoded for contiguous allocate/free, user mapping and read-only protection, page translation, and two-sided guard mappings.

## Important bootstrap assumptions and limits

- The page-table walker accesses page-table frames and newly allocated physical frames through their identity-mapped physical addresses. This relies on the UEFI x86-64 flat/identity-mapping environment inherited after `ExitBootServices`. A dedicated kernel direct-map region is future work; this assumption must be checked on each VM/firmware combination.
- The active firmware CR3 is modified in place. M3 does not yet replace it with an independently constructed LARATIVA-only root.
- The physical bitmap and allocation ledger are static kernel image data in `.data` virtual memory. The PE image's zero-initialized data/BSS virtual size is about 2.1 MiB. Kernel PE sections are hardened after the VMM starts.
- Only the bootstrap processor is initialized. There are no memory-management locks; SMP must not be enabled before allocator/page-table locking and per-CPU handling are implemented.
- Hardware interrupts remain disabled and legacy PIC IRQs remain masked.
- This is a bring-up implementation, not production memory management. It still needs VM and hardware runtime testing, stress tests, fault injection, and review of firmware page-table attributes.

## Build and static checks

Windows PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
python .\tools\check_memory_manager.py
```

Linux/macOS with LLVM tools:

```bash
./build.sh
python3 ./tools/check_memory_manager.py
```

Output: `build/BOOTX64.EFI`, copied to `boot_usb/EFI/BOOT/BOOTX64.EFI`.

## Runtime test recommendation

Use a disposable x86-64 UEFI VM with OVMF and a serial COM1 console. Start with small RAM (for example 256 MiB) and a copy-on-write firmware variable store. Do not run this early kernel on a primary machine. Expected runtime milestones include `[PASS] Physical page allocate/free`, `[PASS] PML4/PDPT/PD/PT mapping...`, and `[PASS] Low/high guard pages remain unmapped...`.

The current build environment has no QEMU/OVMF installed, so those runtime messages are not claimed as observed.


## Firmware handoff note (M8.3)

UEFI may transfer control with CR0.WP already set. A kernel cannot safely describe WP as "deferred" unless it first reads the inherited CR0 state. LARATIVA M8.3 logs CR0, clears inherited WP during bootstrap if needed, verifies the bit is clear, and re-enables WP after PE/page-table hardening.
