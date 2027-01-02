#!/usr/bin/env python3
"""Ensure Linux and Windows build scripts compile the same C/ASM source set."""
from pathlib import Path
import re
root = Path(__file__).resolve().parents[1]
sh = (root / "build.sh").read_text()
ps = (root / "build.ps1").read_text()
sh_sources = {
    item.replace("\\", "/")
    for item in re.findall(r'"\$ROOT/((?:boot|kernel)/[^" ]+\.(?:c|S))"', sh)
}
ps_sources = {
    item.replace("\\", "/")
    for item in re.findall(r"'((?:boot|kernel)\\[^']+\.(?:c|S))'", ps)
}
for source in sorted(sh_sources | ps_sources):
    exists = (root / source).is_file()
    print(("PASS" if exists else "FAIL") + ": source exists: " + source)
print("Linux source count:", len(sh_sources))
print("Windows source count:", len(ps_sources))
missing_windows = sh_sources - ps_sources
missing_linux = ps_sources - sh_sources
for source in sorted(missing_windows):
    print("FAIL: missing from build.ps1: " + source)
for source in sorted(missing_linux):
    print("FAIL: missing from build.sh: " + source)
assert sh_sources == ps_sources and all((root / source).is_file() for source in sh_sources), "build script source lists diverge"
print("PASS: build.sh and build.ps1 source lists match")
assert "/Brepro" in sh and "/Brepro" in ps, "both EFI linkers must use reproducible PE timestamps"
print("PASS: Linux and Windows EFI links request reproducible PE timestamps (/Brepro)")

assert 'CLOCK_VALIDATION_LONG="${LARATIVA_CLOCK_VALIDATION_LONG:-0}"' in sh and "-DLARATIVA_CLOCK_VALIDATION_LONG=1" in sh and "clock-validation-long: $CLOCK_VALIDATION_LONG" in sh, "Linux build must expose and record the long clock test mode"
assert "$ClockValidationLong = if ($env:LARATIVA_CLOCK_VALIDATION_LONG)" in ps and "-DLARATIVA_CLOCK_VALIDATION_LONG=1" in ps and "clock-validation-long: $ClockValidationLong" in ps, "Windows build must expose and record the long clock test mode"

assert "LARATIVA_REAPER_STRESS_FAST=$REAPER_STRESS_FAST" in sh, "build.sh must support reaper-only fast assembly"
assert "LARATIVA_REAPER_STRESS_FAST=$ReaperStressFast" in ps, "build.ps1 must support reaper-only fast assembly"
assert '"$BUILD/TOOLCHAIN.txt"' in sh and "(Join-Path $Build 'TOOLCHAIN.txt')" in ps, "both builds must record toolchain versions"
print("PASS: Linux and Windows builds expose the same reaper stress flag and toolchain manifest")

# Fast reaper demo is an explicit test-only variant on both build platforms.
assert "LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1" in sh, "Linux build must pass stress-mode guard to assembly"
assert "LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1" in ps, "Windows build must pass stress-mode guard to assembly"
assert "LARATIVA_GUARDED_STACK_FAULT_TEST" in sh and "LARATIVA_GUARDED_STACK_FAULT_TEST" in ps, "both builds expose guarded-stack test mode"
assert "LARATIVA_GUARDED_STACK_FAULT_NEGATIVE" in sh and "LARATIVA_GUARDED_STACK_FAULT_NEGATIVE" in ps, "both builds expose the negative CR2 variant"
assert "LARATIVA_IST_FOUNDATION_TEST" in sh and "LARATIVA_IST_FOUNDATION_TEST" in ps, "both builds expose the IST test flag"
assert "LARATIVA_IST_FOUNDATION_NEGATIVE" in sh and "LARATIVA_IST_FOUNDATION_NEGATIVE" in ps, "both builds expose the IST negative mismatch flag"
assert "ist_probe.S" in sh and "ist_probe.S" in ps, "both builds include the test-only IST probe assembly"
assert "ist-foundation-test:" in sh and "ist-foundation-test:" in ps, "both manifests record IST test mode"
assert "guarded_stack_fault.S" in sh and "guarded_stack_fault.S" in ps, "both builds include M3 test-only probe assembly"
assert "guarded-stack-fault-test:" in sh and "guarded-stack-fault-test:" in ps, "both manifests record M3 test mode"

assert 'ELF_LOADER_SMOKE="${LARATIVA_ELF_LOADER_SMOKE:-0}"' in sh and 'LARATIVA_ELF_LOADER_SMOKE=1' in sh, "Linux build must gate the ELF runtime fixture behind an explicit smoke flag"
assert "$ElfLoaderSmoke = if ($env:LARATIVA_ELF_LOADER_SMOKE)" in ps and "build\\elf_smoke_image.c" in ps, "Windows build must compile the generated build/ ELF runtime fixture"
assert '--c-output "$BUILD/elf_smoke_image.c"' in sh and "--c-output (Join-Path $Build 'elf_smoke_image.c')" in ps, "both builds must emit generated smoke source below build/"
assert "kernel/process/elf_smoke_image.c" not in sh and "kernel\\process\\elf_smoke_image.c" not in ps, "builds must not compile generated C from kernel/"
print("PASS: optional ELF runtime fixture is gated consistently in Linux and Windows builds")

assert 'echo "elf-loader-smoke: $ELF_LOADER_SMOKE"' in sh and '"elf-loader-smoke: $ElfLoaderSmoke"' in ps, "both toolchains must record ELF smoke build mode"
print("PASS: Linux and Windows toolchain manifests record ELF-loader smoke mode")

assert 'project-version: 0.10.11' in sh and "'project-version: 0.10.11'" in ps, "both build manifests must identify prototype 0.10.11"
print("PASS: Linux and Windows toolchain manifests identify project version 0.10.11")

assert "LARATIVA_ROOM_ISOLATION_TEST" in sh and "LARATIVA_ROOM_ISOLATION_TEST" in ps
assert "room_isolation_tests.c" in sh and "room_isolation_tests.c" in ps
assert "room_isolation_test.S" in sh and "room_isolation_test.S" in ps
assert "room-isolation-test:" in sh and "room-isolation-test:" in ps
print("PASS: Linux and Windows expose matching test-only room-isolation sources and manifest flag")

assert "LARATIVA_ACTUAL_STACK_OVERFLOW_TEST" in sh and "LARATIVA_ACTUAL_STACK_OVERFLOW_TEST" in ps
assert "actual_stack_overflow_test.c" in sh and "actual_stack_overflow_test.c" in ps
assert "actual_stack_overflow_probe.S" in sh and "actual_stack_overflow_probe.S" in ps
assert "actual-stack-overflow-test:" in sh and "actual-stack-overflow-test:" in ps
print("PASS: Linux and Windows expose matching test-only actual stack-overflow source/assembly and manifest flags")

assert 'LARATIVA_ELF_LOADER_FIRST' in sh and 'LARATIVA_ELF_LOADER_FIRST' in ps, "both builds must expose first-user-process ELF mode"
assert 'LARATIVA_PROCESS_REAPER_ELF_STRESS' in sh and 'LARATIVA_PROCESS_REAPER_ELF_STRESS' in ps, "both builds must expose ELF process reaper stress mode"
assert 'python3 "$ROOT/tools/generate_elf_reaper_image.py" --output-dir "$BUILD"' in sh and "--output-dir $Build" in ps, "both builds must generate the ELF reaper fixture below build/"
assert 'SOURCES+=("$BUILD/elf_reaper_image.c")' in sh and "$Sources += 'build\\elf_reaper_image.c'" in ps, "both builds must compile the generated ELF reaper source from build/"
assert '-I"$BUILD"' in sh and '"-I$Build"' in ps, "both builds must search build/ for generated fixture headers"
assert 'kernel/process/elf_reaper_image.c' not in sh and 'kernel\\process\\elf_reaper_image.c' not in ps, "builds must not compile generated reaper source from kernel/"
print("PASS: Linux and Windows builds expose first-process and ELF-reaper stress configurations using build/ fixtures")

assert 'LARATIVA_LARAFS_ELF_REBOOT_TEST' in sh and 'LARATIVA_LARAFS_ELF_REBOOT_TEST' in ps, "both builds must expose the LaraFS/VFS ELF reboot test flag"
assert 'larafs-elf-reboot-test:' in sh and 'larafs-elf-reboot-test:' in ps, "both toolchains must record the LaraFS/VFS ELF reboot test mode"
assert 'requires LARATIVA_ELF_LOADER_SMOKE=1' in sh and 'requires LARATIVA_ELF_LOADER_SMOKE=1' in ps, "the LaraFS ELF reboot gate must require the generated smoke fixture on both platforms"
print("PASS: Linux and Windows expose and record the same LaraFS/VFS ELF reboot-test build option")
