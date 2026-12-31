# LARATIVA OS Prototype 0.10.2 — ELF Reaper Baseline Fix

## Scope

0.10.2 fixes the stress-test baseline contamination found in review. It does not change the ELF loader ABI or the intentional 16-concurrent-user-process limit.

## Changes

- Before warm-up, the reaper stress task waits until every process ownership record created during boot has been released. This includes demo ring-3 processes and the ELF loader smoke process. It counts `used` ownership records, not merely active flags, so orphaned/incomplete rollback records cannot be ignored.
- The boot drain is bounded by 2,000 scheduler ticks and a 2,000,000-yield watchdog. Timeout fails with an explicit remaining-record count instead of hanging indefinitely.
- Warm-up must itself be reaped and the ownership table must be empty before free-page baseline capture. Two serial markers identify successful drain and post-warm-up baseline capture.
- The stress ELF now verifies initialized RW data, zero-filled BSS at both ends of a two-page range, writes and reads a sentinel on both pages, performs a syscall yield, verifies the values again, and exits. Each child emits `[ELF-REAPER-FAIL]` if any check fails; the QEMU runner rejects that marker.
- Host tests validate the generated fixture's ELF layout, initialized data, diagnostic marker, and required syscall instruction sequences.
- Maximum concurrent user processes is explicitly documented as 16, matching process ownership records and VMM user-space root registry. Scheduler task slots remain 32 and include non-user kernel tasks.

## Runtime runner

`tools/run_elf_reaper_stress_qemu.sh` can either build the stress EFI from the current source (default) or boot an exact prebuilt candidate by setting `ELF_REAPER_EFI=/absolute/path/to/BOOTX64.EFI`. The supplied-candidate mode is intended for independent review against the SHA-256 manifest.

## Validation status

Source/static and host checks must be run from the exact commit. QEMU+OVMF runtime remains pending until the exact `run_elf_reaper_stress_qemu.sh` EFI is booted and its serial log contains both drain markers and the final 1,000-cycle PASS marker, with no `[ELF-REAPER-FAIL]` or kernel fault. This workspace does not have QEMU/OVMF installed, so it must not claim runtime PASS.

## Capacity

There are 32 scheduler task slots but only 16 concurrent user-process ownership records and 16 VMM user-space roots. The intentional process limit is 16 concurrent user processes. The 1,000-cycle stress test is sequential: each child must exit and be reaped before the next one is created. The fixed-array capacity is documented and source-checked; a simultaneous 16-user-process QEMU load test remains unverified.


## Known limitations

- The stress gate is sequential. It does not yet establish concurrent multi-process behavior, fault-terminated ELF cleanup, or rollback under each partial loader failure in QEMU.
- Process ownership and VMM roots cap concurrent user processes at 16 even though the scheduler has 32 total task slots.
- The host fixture test validates image structure and required instructions; only QEMU execution proves that the actual user instructions work under the guest CPU.
