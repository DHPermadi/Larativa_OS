# LARATIVA OS — M4: APIC, Timer, Scheduler and IPC Groundwork

## M4 objective

M4 adds the first interrupt-driven execution model on top of the existing UEFI handoff, x86-64 descriptor tables, interrupt stubs and M3 memory manager. It is a kernel-only, single-processor bring-up milestone. It is not yet a userspace/process-isolation implementation.

## Implemented in source

### Local APIC

- Detects the CPU's MSR and local-APIC feature bits through CPUID.
- Enables the local APIC through `IA32_APIC_BASE` (MSR `0x1B`).
- Supports the current firmware-selected xAPIC MMIO mode and x2APIC MSR mode. It does not switch an already-running machine between those modes.
- xAPIC's MMIO page is installed or hardened as an identity mapping with PWT+PCD cache-control flags before register access.
- Enables the spurious-interrupt vector `0xFF`, sets task priority to zero and masks the local APIC timer until timer startup.
- Acknowledges timer interrupts with the local APIC EOI register/MSR.

### Periodic timer

- Uses local APIC timer vector `0x40` in periodic mode.
- Attempts a best-effort calibration against PIT channel 2 using a nominal 10 ms interval. One measured 10 ms APIC count is used as one 100 Hz timer period.
- Restores the PIT channel-2 speaker/gate control byte after calibration.
- If calibration cannot be trusted, uses a fixed fallback initial count and explicitly reports that the period is uncalibrated. In fallback mode the tick rate is not claimed to be 100 Hz.

### Interrupt-frame context switching

- The common ISR now treats the interrupt dispatcher return value as the frame to restore. Returning the original pointer resumes the interrupted context; returning another saved frame performs a kernel context switch before `IRETQ`.
- The canonical 64-bit long-mode interrupt frame is 176 bytes: 15 saved general-purpose registers, vector, error code, RIP, CS, RFLAGS, RSP and SS.
- In long mode the CPU saves SS:RSP unconditionally, even for same-CPL interrupts and regardless of whether an IST stack is used. `IRETQ` consumes the full five-qword CPU frame (RIP, CS, RFLAGS, RSP, SS).
- The task bootstrap frame supplies the first argument in RCX, starts at a ring-0 code selector, sets IF in RFLAGS, explicitly seeds saved RSP and SS, and reserves a synthetic return slot plus the 32-byte Microsoft x64 shadow area. Its post-IRET RSP is 8 modulo 16 to satisfy the target ABI's function-entry alignment.

### Round-robin scheduler

- Fixed-capacity scheduler with one bootstrap/idle context and up to seven kernel tasks.
- Every local APIC timer tick saves the current interrupt frame and chooses the next READY task in round-robin order.
- Software interrupt vector `0x81` provides cooperative yield and task-exit switching.
- Task stacks are allocated through the M3 guarded-stack API, checked before use, and mapped supervisor-only, writable and non-executable where NX is available.
- The TSS RSP0 value is updated when selecting a task, preparing the descriptor state for a future ring-3 transition.
- Two small kernel worker tasks are included to exercise preemption and IPC when the image is run in a UEFI VM.

### IPC groundwork

- Each task has a fixed eight-message FIFO mailbox.
- `larativa_ipc_send` and `larativa_ipc_receive` are non-blocking APIs.
- Queue metadata is protected by disabling local interrupts around the short critical section. This is a uniprocessor-only critical-section strategy, not an SMP spinlock.
- The demo sender posts a known message to the receiver; the receiver sets an IPC self-test flag when it validates the message.

## Validation performed in this build environment

- Full freestanding C and x86-64 Assembly build with Clang 17 using `-Wall -Wextra -Werror`.
- LLD links an AMD64 PE32+ EFI Application with no external import directory.
- Existing M2 interrupt-source checks pass, including all 256 vector stubs, error-code normalization, frame-layout assertions and the dispatcher-return context-switch path.
- Existing M3 allocator, page-table, permission, guard-page and PE image-layout source checks pass.
- M4 source checks pass for APIC mode detection, xAPIC cache-control mapping, timer/EOI setup, PIT calibration and fallback, returned-frame switching, guarded task stacks, round-robin selection, TSS RSP0 updates and bounded IPC mailboxes.

## Not yet verified

- No UEFI firmware/VM execution was performed in this environment because QEMU/OVMF are not installed here.
- APIC register behavior and PIT calibration have not been observed on real hardware.
- The first timer interrupt, actual stack switch, task counters and IPC self-test flag have not yet been observed over serial.
- No SMP startup, CPU affinity, cross-core interrupt routing, allocator locks or per-CPU state.
- No ring-3, process address spaces, syscall ABI, blocking IPC, scheduler priorities, sleep/wakeup, task reclamation or FP/SIMD state switching.
- Kernel compilation uses general-purpose registers only (`-mgeneral-regs-only`). Kernel tasks must not use floating-point/SIMD until XSAVE/FXSAVE context management is designed and tested.

## VM test plan when QEMU + OVMF are available

1. Create a disposable FAT32 EFI System Partition containing `boot_usb/EFI/BOOT/BOOTX64.EFI`.
2. Boot it with an x86-64 OVMF firmware image and route COM1 to a host terminal/log file.
3. Confirm `[APIC] Local APIC enabled`, then a PIT calibration success message or the explicit fallback message.
4. Confirm scheduler ticks and context-switch counts increase.
5. Confirm both worker iteration counters increase and `IPC=PASS` appears.
6. Repeat with x2APIC enabled and disabled in the VM/firmware configuration where supported.
7. Record firmware version, QEMU version, CPU model, APIC mode, calibration result and serial log for reproducibility.

Do not use an important physical PC or install to a real disk for this early kernel test. Run from a disposable VM first.
