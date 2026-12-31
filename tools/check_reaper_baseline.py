#!/usr/bin/env python3
"""Guard against baseline capture before boot-time user processes are reaped."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
read = lambda name: (ROOT / name).read_text(encoding="utf-8")
proc = read("kernel/process/process.c")
scheduler = read("kernel/sched/scheduler.c")
header = read("kernel/sched/scheduler.h")
kernel = read("kernel/kernel.c")
runner = read("tools/run_elf_reaper_stress_qemu.sh")
release_gate = read("tools/validate_release_0_10.sh")
README = read("README_ID.md")
RELEASE = read("docs/RELEASE_0_10_4.md")
generator = read("tools/generate_elf_reaper_image.py")
host_test = read("tests/test_elf64_reaper_image_host.c")

stress_start = proc.index("void LARATIVA_MS_ABI larativa_process_reaper_stress_task")
stress = proc[stress_start:]
wait_start = proc.index("static bool wait_for_boot_process_records_to_drain")
wait_end = proc.index("static uint32_t spawn_reaper_stress_child", wait_start)
wait_fn = proc[wait_start:wait_end]

api_start = scheduler.index("uint32_t larativa_scheduler_count_unreaped_boot_tasks_before")
api_end = scheduler.index("bool larativa_scheduler_wake_task", api_start)
api_fn = scheduler[api_start:api_end]
reaper_start = scheduler.index("void larativa_scheduler_reap_dead_tasks")
reaper_end = scheduler.index("void larativa_scheduler_get_stats", reaper_start)
reaper_fn = scheduler[reaper_start:reaper_end]

checks = {
    "process capacity is explicitly bounded at 16, matching the VMM root registry":
        "#define LARATIVA_MAX_PROCESS_RECORDS 16u" in proc and "#define LARATIVA_MAX_USER_SPACES 16u" in read("kernel/mm/vmm.c"),
    "boot-process drain counts all used ownership records under IRQ protection":
        "count_used_process_records()" in wait_fn and "larativa_irq_save()" in proc[:wait_start] + wait_fn and "g_process_records[i].used" in proc,
    "boot-process drain includes scheduler task records until TASK_UNUSED/reap completion":
        wait_fn.count("larativa_scheduler_count_unreaped_boot_tasks_before(exclusive_task_id)") >= 2
        and "task_id_limit = larativa_scheduler_current_task_id()" in stress
        and "task->user_mode || task->state == TASK_DEAD || task->state == TASK_REAPING" in api_fn
        and reaper_fn.index("larativa_guarded_stack_destroy(&task->stack)") < reaper_fn.index("task->user_mode = false") < reaper_fn.index("task->state = TASK_UNUSED")
        and "larativa_scheduler_count_unreaped_boot_tasks_before" in header,
    "boot user tasks are created before the stress task and therefore below its ID cutoff":
        kernel.index("larativa_process_create_demo_tasks()") < kernel.index("larativa_process_reaper_stress_task")
        and kernel.index("larativa_process_spawn_elf(") < kernel.index("larativa_process_reaper_stress_task"),
    "boot-process drain is bounded by scheduler ticks and yield watchdog":
        "LARATIVA_REAPER_BOOT_DRAIN_MAX_TICKS" in wait_fn and "LARATIVA_REAPER_BOOT_DRAIN_MAX_YIELDS" in wait_fn,
    "drain completes before stress warm-up spawn":
        stress.index("wait_for_boot_process_records_to_drain") < stress.index('spawn_reaper_stress_child("reaper-warmup")'),
    "warm-up record is gone before free-page baseline is captured":
        stress.index("count_used_process_records() != 0u") < stress.index("larativa_phys_get_stats(&baseline)"),
    "runner requires process-record, scheduler-resource and post-warm-up baseline markers":
        "[REAPER] Boot process records drained before warm-up;" in runner
        and "[REAPER] Boot scheduler task resources drained; pending_boot_tasks=0;" in runner
        and "[REAPER] Baseline captured after boot drain and warm-up reap;" in runner,
    "runner can boot the exact packaged stress EFI without silently rebuilding it":
        'if [[ -n "${ELF_REAPER_EFI:-}" ]]; then' in runner and 'Using supplied ELF reaper EFI candidate:' in runner,
    "runner rejects per-process ELF fixture failure marker": "ELF-REAPER-FAIL" in runner and "PROC-FAULT" in runner,
    "release gate performs three separate Task 1 QEMU stress runs": "for run in 1 2 3; do" in release_gate and release_gate.count("bash tools/run_elf_reaper_stress_qemu.sh") == 1,
    "ELF reaper fixture generator defaults to build/ and supports isolated output directories":
        'default=ROOT / "build"' in generator and '"--output-dir"' in generator
        and 'output_c = args.output_dir / "elf_reaper_image.c"' in generator
        and 'output_h = args.output_dir / "elf_reaper_image.h"' in generator
        and 'kernel/process/elf_reaper_image.c' not in generator
        and 'kernel/process/elf_reaper_image.h' not in generator,
    "ELF stress fixture checks initialized RW, first/last BSS, writes, yield and exits":
        all(token in generator for token in ("DATA_FIRST_DWORD_VA", "DATA_SECOND_DWORD_VA", "BSS_FIRST_QWORD_VA", "BSS_LAST_QWORD_VA", "emit_store_qword_imm32_rip", "SYS"))
        and "[ELF-REAPER-FAIL]" in host_test,
    "docs explicitly describe 16 concurrent user-process slots":
        "16 proses user" in README and "16 concurrent user processes" in RELEASE,
}
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "ELF reaper baseline regression checks failed"
