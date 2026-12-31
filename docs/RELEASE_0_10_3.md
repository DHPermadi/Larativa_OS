# LARATIVA OS Prototype 0.10.3 — ELF Reaper Scheduler-Task Drain

## Scope

This release addresses Task 1 only: the ELF reaper stress gate must not warm up or capture its free-page baseline until all boot-created user processes and their scheduler resources have been fully reaped. No later task from the 10-task queue is included.

## Root cause addressed

0.10.2 drained process ownership records, but the stress gate did not independently assert that every scheduler task record created before the stress worker had completed its own teardown. The process table and scheduler task table are distinct ownership layers. The scheduler may still have a `TASK_DEAD`/`TASK_REAPING` record or guarded kernel stack even when process ownership records are no longer visible. Baseline acceptance therefore requires both layers to be drained.

## Implementation

- The stress worker captures `task_id_limit = larativa_scheduler_current_task_id()`. Boot demo/ELF processes are created in `kernel.c` before the stress task, so their IDs are below this exclusive boundary.
- `larativa_scheduler_count_unreaped_boot_tasks_before()` counts user-mode tasks and any `TASK_DEAD`/`TASK_REAPING` task below the boundary. A user task remains counted until its process address space and guarded kernel stack are reclaimed and the task slot is set to `TASK_UNUSED`.
- `wait_for_boot_process_records_to_drain()` requires both the process ownership count and scheduler unreaped-task count to reach zero. Existing tick and yield watchdogs remain in force.
- Only after that drain does the test spawn and reap a warm-up child, verify no process ownership records remain, and capture the free-page baseline.
- The QEMU runner requires a new scheduler-resource-drain serial marker in addition to the existing record-drain and post-warm-up-baseline markers.

## Tests and acceptance

Static/host checks: `python3 tools/check_reaper_baseline.py`, `bash tests/run_host_tests.sh`, `bash build.sh`, and the source validation scripts.

Runtime acceptance command (must be run three times):

```bash
bash tools/run_elf_reaper_stress_qemu.sh
```

PASS requires three consecutive QEMU+OVMF runs, each showing all drain markers and the 1,000-cycle PASS marker, no panic/fault marker, and identical `baseline_free`/`current_free` at every cycle. QEMU/OVMF are not installed in the current workspace, so the three runtime attempts are recorded as NOT RUN rather than PASS.

## Scope boundaries

The intentional limit remains 16 concurrent user processes; scheduler task table capacity remains 32 total slots. No filesystem, terminal, input, editor, crash-recovery, kill, file-manager, or USB task has been started.

## Workspace result for this task

- `bash build.sh`: PASS (default EFI build).
- Stress-only EFI configuration (ELF smoke + ELF reaper + fast stress demo): PASS (compile/link).
- `python3 tools/check_reaper_baseline.py`: PASS.
- `python3 tools/check_build_source_parity.py`: PASS (47/47 source entries; Linux/Windows manifests identify 0.10.3).
- `bash tests/run_host_tests.sh`: PASS.
- `bash tools/run_elf_reaper_stress_qemu.sh` run 1: NOT RUN, exit code 2; `qemu-system-x86_64` missing.
- Same command run 2: NOT RUN, exit code 2; `qemu-system-x86_64` missing.
- Same command run 3: NOT RUN, exit code 2; `qemu-system-x86_64` missing.
- No serial log exists because QEMU could not start. No runtime PASS is claimed.
