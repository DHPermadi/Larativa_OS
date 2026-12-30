# LARATIVA OS — Kernel Core M2

Date: 2026-12-26
Target: x86-64, UEFI handoff, freestanding C + x86-64 assembly.

> Historical milestone note: this document describes the M2 baseline and its original frame assumptions. Those assumptions were incorrect for 64-bit long mode: the CPU saves SS:RSP unconditionally and IRETQ consumes them. The current corrected frame is 176 bytes; see `M4_APIC_SCHEDULER_IPC.md` for the current contract.

## Implemented in source

### GDT and TSS

- Seven GDT slots: null, ring-0 code/data, ring-3 code/data placeholders, and the two-slot 64-bit TSS descriptor.
- Reloads CS through a far return and reloads DS/ES/SS with the ring-0 data selector.
- Clears FS/GS selectors and the FS_BASE, GS_BASE, and KERNEL_GS_BASE MSRs so the kernel does not inherit firmware thread-local CPU state.
- Loads TR with selector `0x28`.
- Sets RSP0 for a future privilege transition.
- Configures dedicated IST stacks for NMI, double fault, and machine check.

### IDT and exception entry

- Installs 256 16-byte IDT interrupt gates with selector `0x08`.
- Generates a stub for every vector from 0 through 255.
- Normalizes stack layout by supplying a synthetic zero error code for vectors where the CPU does not push one.
- Handles CPU error-code vectors: 8, 10–14, 17, 21, 29, and 30. Vector 20 (#VE) is normalized with a synthetic zero because Intel specifies no CPU-pushed error code.
- Uses IST2 for NMI (2), IST1 for double fault (8), and IST3 for machine check (18).
- Saves all general-purpose registers, aligns the stack for the Microsoft x64 ABI, reserves the 32-byte shadow area, dispatches to C, restores registers, and returns with `iretq`.
- Historical M2 text omitted RSP/SS from same-CPL frames. This is superseded: in 64-bit long mode, hardware always saves SS:RSP, including same-CPL interrupts. The current C frame is 176 bytes.

### Interrupt controller and dispatch

- Remaps the legacy 8259 PIC to vectors 32–47.
- Masks every legacy IRQ line during this bring-up milestone.
- Provides a basic PIC EOI path for vectors 32–47.
- The M2 baseline kept IF clear and all PIC lines masked. M4 adds only the Local APIC periodic timer on vector `0x40`; legacy PIC lines remain masked and general device IRQ routing is still not enabled.

### Debug output

- Initializes COM1 at 115200 baud, 8N1.
- Uses bounded transmitter polling so an absent serial device does not cause an infinite wait.
- Prints the UEFI memory-map summary and core initialization milestones.
- Current diagnostics report the hardware-saved RSP and SS for all long-mode interrupt vectors.

## Built-in smoke tests

On a real UEFI VM with a COM1 serial device, the kernel attempts:

1. `int $0x80` — validates IDT entry, common assembly path, C dispatch and `iretq` return.
2. `int3` — validates the recoverable breakpoint handler and return to the instruction after the breakpoint.

Expected serial messages include:

- `[OK] GDT loaded; kernel segments reloaded; TSS active.`
- `[OK] IDT loaded; exception and interrupt stubs installed.`
- `[PASS] IDT common entry/dispatch/IRET path returned.`
- `[DEBUG] Breakpoint exception (#BP) received and returned.`
- `[READY] GDT + TSS + IDT + CPU exception diagnostics are active.`

These are runtime messages encoded into the binary; they have **not** yet been observed on a running VM in the current build environment.

## Build

Windows PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

Linux/macOS with LLVM tools:

```bash
./build.sh
```

Both scripts produce `build/BOOTX64.EFI` and copy it to `boot_usb/EFI/BOOT/BOOTX64.EFI`.

## VM test outline

Use an x86-64 UEFI VM, OVMF firmware, a writable copy of the OVMF variable store, a FAT volume containing `EFI/BOOT/BOOTX64.EFI`, and a serial console connected to stdio. Do not test this early kernel on a primary machine.

Example QEMU shape (replace firmware paths with the paths installed on the host):

```bash
qemu-system-x86_64 \
  -machine q35,accel=tcg -cpu qemu64 -m 256M \
  -drive if=pflash,format=raw,readonly=on,file=OVMF_CODE.fd \
  -drive if=pflash,format=raw,file=OVMF_VARS.fd \
  -drive format=raw,file=fat:rw:./boot_usb \
  -serial stdio -monitor none -no-reboot -no-shutdown
```

The exact OVMF paths and FAT-drive support vary by QEMU package. If firmware does not auto-launch the fallback path, use the firmware boot manager to launch `EFI/BOOT/BOOTX64.EFI`.

## Explicit limitations

- Build and PE static validation pass; UEFI firmware execution has not been performed in this environment because QEMU/OVMF are not installed.
- Only the bootstrap CPU is initialized. SMP/per-CPU GDT, TSS, and IDT setup is not implemented.
- At M2 there was no APIC/timer/scheduler. M4 adds a single-core ring-0 APIC timer scheduler; IOAPIC routing, real device IRQ handlers, user mode, syscall entry, FPU/SIMD context management and panic framebuffer remain future work.
- The PIC code is legacy bring-up only. Modern systems will use APIC routing before real hardware IRQs are enabled.
- This milestone is not a production-ready kernel and should be tested in a disposable VM first.
