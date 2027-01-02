#!/usr/bin/env python3
"""Static contracts for Prototype 0.10.10 actual guarded kernel task-stack overflow detection."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
read = lambda name: (ROOT / name).read_text(encoding="utf-8")

memory = read("kernel/mm/memory.h")
guarded = read("kernel/mm/guarded_stack.c")
fault = read("kernel/mm/actual_stack_overflow_fault.h")
test = read("kernel/mm/actual_stack_overflow_test.c")
asm = read("kernel/mm/actual_stack_overflow_probe.S")
scheduler = read("kernel/sched/scheduler.c")
interrupts = read("kernel/arch/x86_64/interrupts.c")
ist = read("kernel/arch/x86_64/ist.c")
kernel = read("kernel/kernel.c")
build = read("build.sh")
ps = read("build.ps1")
host = read("tests/run_host_tests.sh")
workflow = read(".github/workflows/larativa-0-10-10-stack-overflow-runtime.yml")
runner = read("tools/run_actual_stack_overflow_qemu.sh")

def require(condition, message):
    if not condition:
        raise SystemExit("FAIL: " + message)
    print("PASS: " + message)

require(all(x in memory for x in ("LARATIVA_STACK_KIND_TASK_KERNEL", "owner_task_id",
                                  "owner_name", "allocation_tag", "larativa_guarded_stack_info_t")),
        "guarded-stack metadata includes kind, allocation tag and task owner identity")
lookup = guarded.split("bool larativa_guarded_stack_lookup_guard", 1)[1].split(
    "\nbool larativa_guarded_stack_is_guard_address", 1)[0]
require("g_guard_records" in lookup and "*out_info = record->info" in lookup and
        all(x not in lookup for x in ("larativa_phys_alloc_pages", "larativa_irq_save", "lock(", "malloc(")),
        "interrupt-time guard lookup is static, read-only, allocation-free and lock-free")
require("g_guard_records[i].info = *info" in guarded and
        guarded.index("g_guard_records[i].info = *info") < guarded.index("g_guard_records[i].active = true"),
        "guard ownership metadata is fully copied before registry publication")

create = scheduler.split("uint32_t larativa_scheduler_create_task", 1)[1].split(
    "uint32_t larativa_scheduler_create_user_task", 1)[0]
user_create = scheduler.split("uint32_t larativa_scheduler_create_user_task", 1)[1].split(
    "uint32_t larativa_scheduler_current_task_id", 1)[0]
for body, label, stack_expr in (
    (create, "kernel task", 'larativa_guarded_stack_create_owned(stack_pages, "task-kernel-stack"'),
    (user_create, "user process kernel", 'larativa_guarded_stack_create_owned(8u, "task-kernel-stack"')
):
    id_index = body.index("task->id = id")
    name_index = body.index("copy_task_name(task->name, name)")
    stack_index = body.index(stack_expr)
    publish_index = body.index("publish_task_slot(id)")
    ready_index = body.index("task->state = TASK_READY")
    require(id_index < name_index < stack_index < publish_index < ready_index,
            f"{label} owner identity is populated before task becomes runnable")

snap = scheduler.split("bool larativa_scheduler_get_current_task_snapshot", 1)[1].split(
    "bool larativa_scheduler_get_task_stack_snapshot", 1)[0]
require("g_current_task" in snap and "TASK_RUNNING" in snap and
        "larativa_irq_save" not in snap and "lock(" not in snap,
        "current task snapshot is read-only and does not acquire scheduler locks")

for condition in (
    "frame->vector != 14u", "(frame->cs & 3u) != 0u",
    "LARATIVA_STACK_OVERFLOW_PF_WRITE_NOT_PRESENT", "guard->owner_task_id != frame->current_task_id",
    "guard->kind != LARATIVA_STACK_KIND_TASK_KERNEL", "guard->low_guard_hit",
    "guard->high_guard_hit", "!frame->current_task_running",
    "frame->saved_rsp != frame->cr2", "frame->handler_rsp < frame->ist4_base",
    "frame->handler_rsp >= frame->ist4_top", "current->active", "current->mapped",
):
    require(condition in fault, "classifier requires " + condition)

dispatch = interrupts.split("larativa_interrupt_dispatch(", 1)[1]
require(dispatch.index("cr2_snapshot =") < dispatch.index("larativa_ist_foundation_try_recover") <
        dispatch.index("actual_stack_overflow_matches") and
        "larativa_guarded_stack_fault_try_recover" in dispatch and
        interrupts.count("larativa_read_cr2()") == 1,
        "CR2 is captured once at dispatcher entry and snapshot is reused by M3, IST and overflow paths")
require("larativa_ist_page_fault_stack_bounds" in ist and
        "larativa_ist_foundation_try_recover" in ist and "cr2_snapshot" in ist,
        "IST4 bounds and supplied CR2 snapshot are used by IST code")
overflow_path = dispatch.split("actual_stack_overflow_matches", 1)[1].split(
    "/* User-mode faults", 1)[0]
require("fatal_halt()" in overflow_path and
        "larativa_scheduler_exit_current_from_interrupt" not in overflow_path and
        "larativa_guarded_stack_destroy" not in overflow_path and
        "larativa_scheduler_reap_dead_tasks" not in overflow_path,
        "accepted kernel overflow fail-stops without task resume, scheduler exit or stack cleanup")

require("larativa_actual_stack_overflow_test_prepare()" in kernel and
        "#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_TEST" in kernel,
        "overflow probe task is only prepared in the opt-in test EFI")
require('"stack-overflow-probe"' in test and "4u" in test and
        "larativa_scheduler_create_task" in test and "LARATIVA_PAGE_SIZE" in test,
        "test-only task uses a four-page guarded kernel stack")
require("subq $4096, %rsp" in asm and "movq %rcx, (%rsp)" in asm and
        "larativa_actual_stack_overflow_probe_fault" in asm and "subq $40, %rsp" in asm,
        "probe consumes stack deterministically and faults on a write at saved RSP")
require("test_actual_stack_overflow_classifier.c" in host and
        "LARATIVA_ACTUAL_STACK_OVERFLOW_TEST" in build and
        "LARATIVA_ACTUAL_STACK_OVERFLOW_TEST" in ps,
        "host classifier is included and both build systems gate runtime probe")
require("BASE_COMMIT=b57b0040c6eb2408d485098f426c6e41d76459b3" in workflow and
        "git merge-base --is-ancestor" in workflow and "git diff --quiet" in workflow and
        "git log --reverse" in workflow and "GITHUB_SHA" in workflow,
        "workflow pins baseline, verifies source identity and STATUS isolation, and records commits")
require("positive-1" in runner and "positive-2" in runner and "positive-3" in runner and
        "negative-other-owner" in runner and "negative-high-guard" in runner and
        "ACTUAL_STACK_OVERFLOW_DETECTED" in runner and "double fault" in runner.lower() and
        "triple fault" in runner.lower(),
        "QEMU runner enforces three positives, two negatives and rejects DF/triple fault")
print("PASS: Prototype 0.10.10 static source contracts")
