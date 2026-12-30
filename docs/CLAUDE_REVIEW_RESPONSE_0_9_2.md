# Independent Claude Review Response — LARATIVA OS 0.9.2

This note maps the requested 0.9.1 follow-up actions to the 0.9.2 source and acceptance tooling. It is not a claim that the new QEMU runtime suites have passed.

## Requested action 1 — CI must require ring-3, H1 and H2 runtime suites

Implemented:
- `.github/workflows/m9-m14-foundations.yml` installs Clang, LLD, QEMU x86 and OVMF, then runs `tools/validate_release_m9_m14.sh`.
- The release gate requires the baseline UEFI boot, three ring-3 variants, the 1,000-cycle process-reaper stress test, H1 timeout and bad-CID injections, H2 all/keyboard-only/mouse-only route-failure variants, and the LARAFS two-boot persistence test.
- The H2 runner requires serial markers proving the expected IRQ route failure was injected before accepting the F3 polling-fallback marker. Keyboard-only and mouse-only cases reject the unexpected second IRQ failure marker.
- `check_runtime_fault_gates.py` checks that these suites are wired into the release gate and GitHub Actions.

Not executed here:
- The workflow has not been pushed/triggered on GitHub.
- Local QEMU/OVMF gates exit 2 because `qemu-system-x86_64` is unavailable.

## Requested action 2 — process reaper and 1,000-cycle test

Implemented in source:
- `kernel/process/process.c`: process resource ownership, retryable partial-spawn rollback, process teardown/reap helpers and opt-in 1,000-cycle test.
- `kernel/process/process.h`: reaper interface.
- `kernel/mm/vmm.c` and `kernel/mm/memory.h`: user page unmap and destruction of only the owned user page-table subtree/root.
- `kernel/mm/guarded_stack.c`: guarded stack reclamation and virtual slot reuse.
- `kernel/sched/scheduler.c`: deferred reaping only from bootstrap idle context; task slot reuse only after all resources have been released.
- `tools/check_process_reaper.py`: static ownership/ordering/retry checks.
- `tools/run_process_reaper_qemu.sh`: QEMU stress runner; it requires a marker showing 1,000 create/exit cycles and equality of free physical bytes to the post-warm-up baseline.

Validation here:
- Static process-reaper checks PASS.
- The 1,000-cycle stress build compiles.
- Runtime 1,000-cycle test is pending QEMU/OVMF.

## Requested action 3 — LaraFS write/flush/reboot/readback

Implemented:
- `kernel/kernel.c`: opt-in first-boot write/flush/readback and second-boot marker verification.
- `tools/mk_larafs_image.py`: creates the disposable test image.
- `tools/run_larafs_reboot_persistence_qemu.sh`: uses the same disposable NVMe image for two distinct UEFI boots.
- `tests/test_larafs_host.c` and `tests/run_host_tests.sh`: host test saves the image in one process and opens/verifies it from a separate process.

Validation here:
- Host separate-process disk-image persistence PASS.
- QEMU two-boot NVMe persistence kernel compiles.
- Real UEFI reboot/readback is pending QEMU/OVMF.

Safety boundary:
- Only the explicit test build enables storage write.
- Never run this persistence test against a host/production disk.
- LARAFS v1 has no journal/COW or power-loss recovery; a clean two-boot marker test does not prove crash consistency.

## Requested action 4 — calibrated NVMe timeout and CAP.TO

Implemented:
- `kernel/arch/x86_64/apic.c`: invariant-TSC check and PIT-based calibration into a monotonic microsecond clock.
- `kernel/arch/x86_64/apic.h`: monotonic clock interface.
- `kernel/drivers/storage/nvme.c`: removes spin-count controller-ready timeout and uses CAP.TO for controller-ready transitions; command-completion polling uses its own monotonic software deadline.
- Existing CID validation, queue quarantine and DMA buffer pinning remain in place.
- `tools/check_nvme_deadlines.py` and host NVMe queue-contract tests cover these invariants.

Validation here:
- Static checks and CAP.TO/deadline host tests PASS.
- Both H1 fault-injection variants compile.
- QEMU fault injection not run locally.

## Reproducible EFI timestamp

Both `build.sh` and `build.ps1` now pass `/Brepro` to LLD. A source-contract test enforces this. Two consecutive Linux builds of this source/toolchain produced the same EFI SHA-256. The PowerShell build was not run in this workspace.

## Current verification summary

| Check | Result in this workspace |
|---|---|
| Clean Clang/LLD EFI build | PASS |
| `tools/validate.sh` | PASS |
| Full host suite | PASS |
| Process reaper source/static invariants | PASS |
| NVMe monotonic deadline/CAP.TO invariants | PASS |
| H1/H2/reboot gate contract checks | PASS |
| H1 timeout/bad-CID build variants | PASS |
| H2 all/keyboard-only/mouse-only build variants | PASS |
| 1,000-cycle reaper build | PASS |
| LARAFS reboot-test build | PASS |
| Three ring-3 demo build variants | PASS |
| Repeated Linux build hash with `/Brepro` | PASS (two builds identical) |
| QEMU/OVMF runtime | PENDING — emulator unavailable |
| PowerShell build | NOT TESTED — pwsh unavailable |
| Physical hardware, SMP | NOT TESTED |

Claude's 0.9.1 QEMU results relayed by the user (ring-3 3/3, H1/H2 injections, and 5,000-byte non-aligned NVMe write/flush/readback) remain external evidence for 0.9.1. The report noted a different EFI hash and did not establish why. It does not prove the new 0.9.2 reaper/timer code.

## Questions for the next independent review

1. Audit user page-table teardown against every shared kernel/firmware mapping and all allocation rollback paths. Confirm there is no path that frees the currently active CR3 or stack.
2. Audit the reaper's interrupt/lock context and verify task state cannot be reused before page-table, physical-page and stack reclamation completes.
3. Audit invariant-TSC calibration and monotonic conversion assumptions across the supported VM CPU model. Confirm CAP.TO is used only for controller-ready waits and command timeout is separately bounded.
4. In QEMU, run all six release gates against the exact 0.9.2 EFI; archive serial/QEMU logs and EFI hash.
5. Run the 1,000-cycle test and prove free physical bytes return exactly to the post-warm-up baseline.
6. Run the LaraFS test on a disposable virtual NVMe image across two separate UEFI boots; verify the same file bytes and confirm no neighboring bytes change.
7. Do not add a general ELF loader until the process-reaper runtime gate passes.
