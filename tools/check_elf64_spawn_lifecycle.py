#!/usr/bin/env python3
"""Static contracts for first-process ELF creation, task capacity, and ELF reaper stress."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
read = lambda p: (root / p).read_text(encoding="utf-8")
proc = read("kernel/process/process.c")
sched = read("kernel/sched/scheduler.c")
kernel = read("kernel/kernel.c")
build = read("build.sh")
ps = read("build.ps1")
elf_runner = read("tools/run_elf64_loader_qemu.sh")
reaper_runner = read("tools/run_elf_reaper_stress_qemu.sh") if (root / "tools/run_elf_reaper_stress_qemu.sh").exists() else ""
checks = {
    "ELF address space is created before querying user-region base": proc.index("larativa_vmm_space_create(pending_process_identity(record), &record->root)", proc.index("larativa_process_spawn_elf")) < proc.index("larativa_vmm_user_region_base()", proc.index("larativa_process_spawn_elf")),
    "new root ownership flag set before user-region base lookup": proc.index("record->root_created = true", proc.index("larativa_process_spawn_elf")) < proc.index("larativa_vmm_user_region_base()", proc.index("larativa_process_spawn_elf")),
    "spawn failures log differentiated reasons": all(x in proc for x in ("invalid image pointer or empty image", "process ownership table is full", "ELF header or PT_LOAD layout rejected", "could not create isolated address space", "could not allocate or map a PT_LOAD page", "scheduler task capacity")),
    "scheduler supports 32 task slots for combined test configurations": "#define LARATIVA_MAX_TASKS 32u" in sched,
    "process ownership and VMM roots remain explicitly bounded at 16": "#define LARATIVA_MAX_PROCESS_RECORDS 16u" in proc and "#define LARATIVA_MAX_USER_SPACES 16u" in read("kernel/mm/vmm.c"),
    "first-ELF gate skips demo ring-3 creation": "#ifdef LARATIVA_ELF_LOADER_FIRST" in kernel and kernel.index("#ifdef LARATIVA_ELF_LOADER_FIRST") < kernel.index("larativa_process_create_demo_tasks()"),
    "first-ELF build option requires smoke fixture in Linux and Windows scripts": "LARATIVA_ELF_LOADER_FIRST=1 requires LARATIVA_ELF_LOADER_SMOKE=1" in build and "LARATIVA_ELF_LOADER_FIRST=1 requires LARATIVA_ELF_LOADER_SMOKE=1" in ps,
    "ELF reaper mode calls ELF spawn for warm-up and cycles": "larativa_process_spawn_elf(larativa_elf_reaper_image" in proc and "spawn_reaper_stress_child" in proc,
    "ELF reaper build is gated on explicit stress option": "LARATIVA_PROCESS_REAPER_ELF_STRESS=1 requires LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1" in build and "LARATIVA_PROCESS_REAPER_ELF_STRESS=1 requires LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1" in ps,
    "first-process QEMU runner enables first-user-process build": "LARATIVA_ELF_LOADER_FIRST=1" in elf_runner and "first-user-process gate active" in elf_runner,
    "ELF reaper QEMU runner requires 1000-cycle ELF marker": "ELF process reaper: 1000 create/exit cycles" in reaper_runner,
}
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "ELF spawn lifecycle contracts failed"
