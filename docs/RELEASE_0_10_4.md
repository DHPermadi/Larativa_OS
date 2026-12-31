# LARATIVA OS Prototype 0.10.4 — Task 1 Clock Gate Retry

## Scope

This release addresses only Task 1 of the user's ten-task queue. It does not start Task 2 or add filesystem execution features.

## Problem

A single short 100-tick LAPIC/monotonic-clock sample could fail the ±5% cross-check under transient QEMU TCG host scheduling jitter. Claude reported one 1.082939-second sample for 100 LAPIC ticks (8.3% high), while the other two runs passed. A single outlier disabled NVMe for the entire boot even though the clock was stable on subsequent independent runs.

## Change

- The normal boot trust gate makes up to three independent measurement attempts.
- Before each attempt, the calibrated 100 Hz LAPIC timer is restarted and the monotonic start time plus LAPIC tick count are captured for that window.
- Each attempt is checked against the existing ±5% tolerance. A matching attempt accepts the clock immediately.
- Failed attempts are logged as `result=RETRY`; the third failed attempt is logged as `result=FAIL` and only then marks the clock unavailable and disables NVMe.
- Each attempt retains the monotonic elapsed-time deadline and hard spin-count watchdog. The gate does not use `HLT` while waiting for its own interrupt.
- The existing success marker remains unchanged for compatibility with QEMU acceptance scripts.

## Serial diagnostics

Each measurement line uses this shape:

```text
[CLOCK-CHECK] attempt=1/3 source=acpi-pm-timer elapsed_us=... lapic_ticks=... expected_us=... spins=... result=RETRY
[CLOCK-CHECK] attempt=1 reason=elapsed clock disagrees with LAPIC ticks.
[CLOCK-CHECK] Retrying independent measurement window.
```

A successful attempt still emits:

```text
[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.
```

If all attempts fail, the gate logs a final failure and leaves NVMe disabled.

## Tests

- `tests/test_clock_validation_host.c` validates accept-on-first-pass, retry after attempt 1, retry after attempt 2, and exhaustion after attempt 3.
- `tools/check_pm_timer_clock.py` checks the three-attempt loop, per-attempt diagnostics, bounded watchdogs, and fail-closed behavior.
- `tools/run_elf_reaper_stress_qemu.sh` requires at least one bounded clock-attempt measurement line and the existing clock PASS marker.
- `tools/run_clock_accuracy_qemu.sh` also checks the attempt count and allows up to 75 seconds for the dedicated 15-second window to retry up to three times.
- `tools/validate_release_0_10.sh` runs the ELF reaper QEMU gate three separate times.

## Local workspace result

The local workspace completed the clean default/stress EFI builds, host suite, clock/reaper/source validators, 47/47 Linux/Windows source-list parity, shell checks, and targeted Clang Static Analyzer on the changed `apic.c`. The full 19-unit analyzer invocation timed out after five PASS lines, and the combined `tools/validate.sh` invocation also exceeded the workspace limit; both aggregate results are INCOMPLETE. QEMU and OVMF are unavailable here, so the three required QEMU runs are **NOT RUN** in this workspace. The source change is not runtime-accepted until all three exact-commit QEMU+OVMF runs show the 1,000-cycle reaper PASS marker, no panic, and free memory returning to baseline.

## Scope limits

- The intentional process limit remains 16 concurrent user processes; scheduler capacity is 32 total task slots.
- Task 2 and later tasks remain unstarted.
- NVMe remains fail-closed after three failed clock attempts.
- This does not prove physical clock accuracy on real hardware, SMP safety, power-loss behavior, or filesystem crash consistency.
