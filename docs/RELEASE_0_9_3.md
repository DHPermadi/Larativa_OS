# LARATIVA OS Prototype 0.9.3 — Clock fallback and reaper gate

## Why this release exists

Claude's 0.9.2 review reported that QEMU TCG did not advertise invariant TSC. The 0.9.2 source consequently logged `NVMe will remain disabled`; in a separate test copy, Claude reported H1 and LaraFS two-boot passing after a clock fix. Claude also reported that the unmodified reaper gate reached about 367 of 1,000 processes before the original 180-second timeout, and that a test-only fast user task completed in about three minutes. The findings were relayed by the user; raw runtime logs were not attached to this workspace.

## Clock source policy

1. Prefer invariant TSC only when CPUID advertises it and PIT calibration produces a sane frequency.
2. If unavailable/unusable, decode ACPI FADT legacy `PM_TMR_BLK` or System-I/O `X_PM_TMR_BLK` GAS. Accept only aligned System-I/O, 24/32-bit timer descriptors with supported access size and a valid 16-bit port range.
3. PM timer runs at 3,579,545 Hz. A 24-bit counter wraps approximately every 4.69 seconds. Deltas are accumulated during `larativa_clock_now_us()` and every periodic local APIC timer interrupt.
4. If neither clock is usable, deadline-clock readiness remains false, NVMe remains disabled, and serial log explains the reason. HPET fallback is not implemented.

## Reaper stress gate

`LARATIVA_REAPER_STRESS_FAST=1` is test-only. It selects a CPL3 child that writes its marker, performs one syscall yield, then exits. The ordinary user demo still performs its original 16 yield calls. The reaper test still creates and exits exactly 1,000 children and requires free physical bytes to return to the post-warm-up baseline. The QEMU runner defaults to 600 seconds; set `PROCESS_REAPER_RUN_SECONDS` to override it.

## Diagnostics and toolchain identity

Process diagnostics use ordinary newline escapes. Both `build.sh` and `build.ps1` emit `build/TOOLCHAIN.txt` with Clang/LLD version, target and build flags. `/Brepro` is enabled for PE linking. Identical hashes are expected for identical sources, build flags and exact toolchain; cross-version or cross-platform hash identity is not guaranteed.

## CI / required tests

`.github/workflows/larativa-0-9-3-runtime.yml` runs on push, pull request and manual dispatch. It installs Clang, LLD, QEMU x86 and OVMF, then calls `tools/validate_release_0_9_3.sh`, which includes source/host/static/analyzer checks, baseline boot, three ring-3 variants, 1,000-cycle reaper, H1 timeout/bad-CID, H2 route-failure variants and LaraFS two-boot persistence.

## Verification in this workspace

- `bash build.sh`: PASS.
- `bash tools/validate.sh`: PASS, exit code 0 (full host/static/18-translation-unit Clang analyzer).
- Reaper stress-specific ring-3 image compilation: PASS; default EFI was rebuilt afterward.
- QEMU/OVMF: unavailable in this workspace; no runtime acceptance is claimed here.
- GitHub Actions: workflow configured but not executed because repository is not pushed/triggered.
- PowerShell build, SMP, physical devices, power-loss recovery, xHCI controller enumeration and NIC/TLS runtime remain untested.

NVMe write remains disabled by default. Persistent tests must use disposable virtual disks. LARAFS v1 has no journal/COW or crash-consistency guarantee.
