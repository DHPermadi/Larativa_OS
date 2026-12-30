# Response to Claude Review — LARATIVA OS 0.9.4

## High finding: PM timer width is not GAS bit_width

Applied in `kernel/firmware/acpi_pm_timer_contract.h`:
- FADT `TMR_VAL_EXT` determines counter resolution: clear = 24-bit, set = 32-bit.
- Extended `X_PM_TMR_BLK` GAS is validated as a 32-bit System-I/O register access; GAS access width is not used as counter resolution.
- Host tests cover GAS width 32 with `TMR_VAL_EXT` clear (24-bit counter) and set (32-bit counter), plus invalid GAS fallback to valid legacy `PM_TMR_BLK`.

## Additional clock hardening

- Hardware PM timer reads are sampled three times; wrap-aware closest-pair selection tolerates one isolated bad read and rejects incoherent samples.
- Before NVMe initialization, the selected clock is compared against 1,500 calibrated 100 Hz LAPIC ticks (15 seconds), with 5% tolerance. NVMe remains disabled unless this check passes.
- NVMe controller-ready and command-completion loops use monotonic deadlines plus independent hard poll ceilings.
- All six QEMU runtime runners require the exact clock accuracy PASS marker. The H1 runner initializes and observes `CLOCK_FOUND`; a static regression test checks this.
- Reaper fast demo requires explicit stress mode in both build scripts and assembly; normal demo remains unchanged.
- Duplicate `0x` logging prefixes are fixed.

## Workspace evidence

- Clean default EFI build PASS.
- `tools/validate.sh` PASS: core/M8.5/M9–M14 source checks, host tests, synthetic FADT/PM timer tests, 16 runtime-gate contract checks, build source parity and Clang Static Analyzer (18 translation units).
- Shell syntax checks PASS for `build.sh` and all `tools/*.sh`.
- Reaper guard test: fast mode alone is rejected; explicit stress mode compiles; final default EFI restored.
- Two consecutive default builds with local Swift Clang 17.0.0 / LLD 17.0.0 produced identical EFI SHA-256 under `/Brepro`.
- Exact local EFI SHA-256: `a23d66592c88f55eada99f96d19f79fd7f32a143504576d2471625eb12853e6b`.
- Full release gate passed source/host/static stages then stopped at QEMU baseline boot (exit code 2) because QEMU is absent. No runtime result is claimed by this workspace.

## Toolchain / CI

- Local workspace: Swift Clang 17.0.0 and LLD 17.0.0.
- GitHub Actions workflow pins upstream LLVM 17.0.6, installs QEMU + OVMF, runs all runtime gates and uploads exact-commit logs/artifacts.
- CI has not been triggered from this workspace. Hashes from different compiler distributions/versions are not expected to match; compare only matching toolchains, source and flags.

## Still open

- QEMU/OVMF clock check on q35, exact boot, ring-3 variants, 1,000-cycle reaper, H1/H2 injection and LaraFS NVMe two-boot persistence must run on the exact same commit and EFI.
- Windows PowerShell build, physical hardware, SMP and power-loss testing remain unverified.
- LaraFS v1 has no journal/COW or power-loss recovery. NVMe writes remain disabled by default; use only disposable VM disks.
- General ELF loader remains blocked until exact-commit runtime acceptance is green.
