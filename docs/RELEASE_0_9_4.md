# LARATIVA OS Prototype 0.9.4

## Clock correctness patch

- FADT `TMR_VAL_EXT` determines the PM timer counter width (24/32 bits). The X_PM_TMR_BLK GAS is validated as a 32-bit register access; GAS `bit_width` is not used as the counter resolution.
- PM timer reads use three wrap-aware samples and retain the closest consistent pair. This is covered by synthetic host cases for normal progression, 24-bit wrap, a single outlier, and incoherent samples.
- Before NVMe initialization, boot starts a calibrated 100 Hz LAPIC timer and compares the selected monotonic source over at least 1,500 ticks (15 seconds), accepting at most 5% deviation.
- NVMe initialization fails closed if the clock accuracy gate is not passed. Both controller-ready and command loops have independent time deadlines and hard poll-count ceilings as a watchdog against a stalled clock.
- PM timer and ACPI logs no longer duplicate the `0x` prefix. The H1 QEMU runner explicitly tracks the clock marker before accepting injection markers.
- `LARATIVA_REAPER_STRESS_FAST=1` is rejected unless `LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1` is also set. Normal demo retains its 16-yield behavior.

## Validation

Host/static validation is run separately from QEMU/OVMF. Local toolchain: Swift Clang 17.0.0 and LLD 17.0.0. CI is pinned to upstream LLVM 17.0.6; hashes are compared only when toolchain, source and flags match. Every QEMU runtime suite now requires the exact clock-accuracy PASS marker before accepting its own result. CI pins LLVM 17.0.6 and uploads exact-commit artifacts. Physical hardware, SMP, power-loss recovery, full xHCI, network packet I/O/TLS, audio streaming and GPU acceleration remain unverified.
