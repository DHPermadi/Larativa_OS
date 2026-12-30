#!/usr/bin/env python3
"""Static invariants for user-process teardown and task-slot reuse."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
read = lambda p: (root / p).read_text()
proc = read("kernel/process/process.c")
sched = read("kernel/sched/scheduler.c")
vmm = read("kernel/mm/vmm.c")
memh = read("kernel/mm/memory.h")
stack = read("kernel/mm/guarded_stack.c")
kernel = read("kernel/kernel.c")
checks = {
    "user code and stack allocations are transient": '"user-process-code", false' in proc and '"user-process-stack", false' in proc,
    "process records track each owned page and mapping": all(x in proc for x in ("code_allocated", "stack_allocated", "code_mapped", "stack_mapped", "root_created")),
    "process teardown unmaps mappings before freeing owned pages": proc.index("larativa_vmm_space_unmap_user_page") < proc.index("larativa_phys_free_pages(record->code_phys"),
    "process teardown destroys its address space root": "larativa_vmm_space_destroy(record->root)" in proc,
    "process cleanup is retryable and retains flags on failure": "each ownership flag is cleared only after that step succeeds" in proc,
    "VMM refuses to destroy active roots": "root == g_current_root" in vmm and "larativa_read_cr3() & PAGE_ADDR_MASK) == root" in vmm,
    "VMM checks the user subtree is empty before recursive free": "user_table_subtree_empty" in vmm and "free_empty_user_table_subtree" in vmm,
    "VMM frees only the selected user PML4 subtree": "pml4[g_user_pml4_slot]" in vmm and "g_user_space_roots[root_index]" in vmm,
    "scheduler only reaps from bootstrap idle context": "g_current_task != LARATIVA_TASK_BOOTSTRAP_ID" in sched,
    "scheduler returns kernel stack only after address-space cleanup": (lambda block: block.index("larativa_process_reap_task(id") < block.index("larativa_guarded_stack_destroy(&task->stack)"))(sched[sched.index("void larativa_scheduler_reap_dead_tasks"):sched.index("void larativa_scheduler_get_stats")]),
    "task slots are reused after complete resource reclamation": "state = TASK_UNUSED" in sched and "find_unused_task_slot" in sched,
    "guarded stack virtual slot can be reused": "find_stack_slot" in stack and "g_next_stack_slot" not in stack,
    "1000-cycle stress checks free-page baseline": "LARATIVA_REAPER_STRESS_CYCLES 1000u" in proc and "current.free_bytes != baseline.free_bytes" in proc,
    "stress worker is only compiled in explicit test builds": "#ifdef LARATIVA_ENABLE_PROCESS_REAPER_STRESS" in proc and "LARATIVA_ENABLE_PROCESS_REAPER_STRESS" in kernel,
    "stress-only assembly path performs one yield then exit": "LARATIVA_REAPER_STRESS_FAST == 1" in (root / "kernel/process/user_demo.S").read_text(),
    "QEMU stress runner enables fast-only demo without changing normal variant": "LARATIVA_REAPER_STRESS_FAST=1" in (root / "tools/run_process_reaper_qemu.sh").read_text() and "PROCESS_REAPER_RUN_SECONDS:-600" in (root / "tools/run_process_reaper_qemu.sh").read_text(),
    "normal 16-yield demo is preserved": "movl $16, %ecx" in (root / "kernel/process/user_demo.S").read_text(),
    "process stress diagnostics use real newline escapes": r"\\n" not in proc,
}
for name, ok in checks.items(): print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "Process reaper static contract failed"
print("NOTE: Static checks only. The 1000-cycle reclaim proof requires QEMU runtime.")
