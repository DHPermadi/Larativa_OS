#!/usr/bin/env python3
"""Static invariants for Prototype 0.10.12 ring-3 memory boundary hardening."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]

def read(path):
    return (ROOT / path).read_text(encoding="utf-8")

def require(condition, message):
    if not condition:
        print(f"FAIL: M10 memory boundary: {message}")
        raise SystemExit(1)
    print(f"PASS: M10 memory boundary: {message}")

vmm = read("kernel/mm/vmm.c")
memory_h = read("kernel/mm/memory.h")
process = read("kernel/process/process.c")
process_h = read("kernel/process/process.h")
interrupts = read("kernel/arch/x86_64/interrupts.c")
syscall = read("kernel/syscall/syscall.c")
scheduler = read("kernel/sched/scheduler.c")
diagnostics = read("kernel/mm/diagnostics.c")
fixtures_c = read("kernel/process/memory_boundary_tests.c")
fixtures_s = read("kernel/process/memory_boundary_test.S")
build_sh = read("build.sh")
build_ps = read("build.ps1")
lifecycle = read("tools/check_elf64_spawn_lifecycle.py")
parity = read("tools/check_build_source_parity.py")

create = vmm.index("bool larativa_vmm_space_create(")
audit = vmm.index("audit_inherited_user_mappings(source", create)
allocate = vmm.index("uint64_t root_phys = allocate_table_page()", create)
require(audit < allocate, "inherited page-table audit occurs before process root allocation/publication")
require("source[i] & ~PAGE_USER" in vmm, "inherited kernel/firmware PML4 entries are copied supervisor-only")
require("audit_mark_table" in vmm and "level != level" in vmm, "page-table cycles/level reuse fail closed")
require("larativa_vmm_translate(table_physical" in vmm, "audited page-table pages must be identity-mapped supervisor memory")
require("if (pml4_entry & PAGE_PS)" in vmm and "level == 1u || (entry & PAGE_PS)" in vmm,
        "invalid PML4 large-page bit is rejected and valid 1 GiB/2 MiB leaves are audited")
require("effective_mapping_flags" in vmm and "if (!(entries[i] & PAGE_USER)) user = false;" in vmm,
        "effective USER permission is ANDed across page-table levels")
require("if (!(entries[i] & PAGE_WRITE)) writable = false;" in vmm and "if (entries[i] & PAGE_NX) nx = true;" in vmm,
        "effective RW/NX permissions are combined across page-table levels")
require("if (user || g_current_root != g_kernel_root)" in vmm,
        "generic VMM map API denies USER and non-kernel roots")
require("REJECT_RESERVED_USER_SLOT" in vmm and "REJECT_NON_KERNEL_UNMAP" in vmm,
        "generic kernel map/unmap/protect APIs reject the private process slot")
require("root == g_current_root" in vmm and "LARATIVA_VM_USER | LARATIVA_VM_WRITE" in diagnostics,
        "process USER mapping API is restricted to inactive process roots and tested")
require("((virtual_address >> 39) & 0x1FFu) != g_user_pml4_slot" in vmm and
        "((flags & LARATIVA_VM_WRITE) && (flags & LARATIVA_VM_EXEC))" in vmm,
        "process USER maps are confined to the private PML4 slot and reject W+X")
require("larativa_vmm_space_protect_user_page" in vmm and
        "larativa_vmm_space_protect_user_page" in memory_h,
        "process-specific USER permission changes use a separate API")

require("LARATIVA_SECURITY_INHERITED_USER_MAPPING" in memory_h and
        "LARATIVA_SECURITY_USER_PAGE_FAULT" in memory_h and
        "larativa_security_log_event" in memory_h,
        "security event IDs and logger API are declared")
require("[SECURITY] decision=DENY task=" in vmm and "action=" in vmm,
        "security events include task, violation, address/detail and action")
require("pending_process_identity(record)" in process and
        "larativa_vmm_space_create(pending_process_identity(record), &record->root)" in process,
        "address-space audit receives pending process identity before scheduler task ID exists")
require("LARATIVA_SECURITY_USER_PAGE_FAULT" in interrupts and
        "LARATIVA_SECURITY_USER_GENERAL_PROTECTION" in interrupts and
        '"TERMINATE_TASK"' in interrupts,
        "ring-3 CPU faults are logged and terminate only the offending task")
require("larativa_vmm_space_user_range" in syscall and
        "LARATIVA_SECURITY_USER_SYSCALL_POINTER" in syscall and
        "(uint64_t)-14" in syscall,
        "WRITE validates user pointers and returns -EFAULT on rejection")
require("[PROC] RING3_EXIT task=" in scheduler, "ring-3 normal EXIT is identifiable per task")
require("larativa_vmm_boundary_self_test" in diagnostics and
        "Inherited effective-USER mapping outside private slot rejected and logged" in diagnostics,
        "synthetic inherited USER mapping is rejected and logged by the VMM self-test")

for fixture in ("larativa_mb_kernel_read_start", "larativa_mb_kernel_write_start",
                "larativa_mb_process_read_start", "larativa_mb_process_write_start",
                "larativa_mb_port_io_start", "larativa_mb_mmio_read_start",
                "larativa_mb_bad_write_start", "larativa_mb_private_owner_start"):
    require(fixture in fixtures_s, f"ring-3 negative fixture exists: {fixture}")
require("MB_EXPECTED_PAGE_FAULTS 5ULL" in fixtures_c and
        "MB_EXPECTED_GENERAL_PROTECTION 1ULL" in fixtures_c and
        "MB_EXPECTED_SYSCALL_POINTER_DENIALS 4ULL" in fixtures_c,
        "runtime monitor checks exact page-fault, general-protection and invalid-pointer event counts")
require("KERNEL_CANARY_UNCHANGED" in fixtures_c and
        "private canary survived both cross-process attacks" in fixtures_s,
        "kernel and process-private canaries are verified after attacks")
require("LARATIVA_MEMORY_BOUNDARY_TEST" in build_sh and
        "kernel/process/memory_boundary_tests.c" in build_sh and
        "kernel/process/memory_boundary_test.S" in build_sh,
        "Linux build includes hostile fixtures only under the opt-in test flag")
require("LARATIVA_MEMORY_BOUNDARY_TEST" in build_ps and
        "kernel\\process\\memory_boundary_tests.c" in build_ps and
        "kernel\\process\\memory_boundary_test.S" in build_ps,
        "Windows build source parity includes opt-in hostile fixtures")
require("larativa_vmm_space_create(pending_process_identity(record), &record->root)" in lifecycle,
        "ELF lifecycle static contract uses the requester-aware address-space API")
require("'project-version: 0.10.12'" in parity and "0.10.12" in build_sh and "0.10.12" in build_ps,
        "Linux/Windows build manifest parity is version 0.10.12")

print("PASS: all M10 ring-3 memory-boundary source invariants verified")
