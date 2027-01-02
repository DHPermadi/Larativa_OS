$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$Build = Join-Path $Root 'build'
New-Item -ItemType Directory -Force -Path $Build | Out-Null

$Clang = (Get-Command clang -ErrorAction SilentlyContinue).Source
$Linker = (Get-Command lld-link -ErrorAction SilentlyContinue).Source
if (-not $Clang -or -not $Linker) {
    Write-Host 'LARATIVA build tools are missing.' -ForegroundColor Yellow
    Write-Host 'Install LLVM for Windows (includes clang and lld-link), then reopen PowerShell.'
    Write-Host 'Official LLVM releases: https://github.com/llvm/llvm-project/releases'
    exit 1
}

$Common = @('--target=x86_64-pc-win32-coff', '-std=c11', '-O2', '-ffreestanding',
    '-fno-stack-protector', '-fno-builtin', '-fno-unwind-tables',
    '-fno-asynchronous-unwind-tables', '-mno-red-zone', '-mgeneral-regs-only',
    '-Wall', '-Wextra', '-Werror', "-I$Root\kernel\include", "-I$Root\kernel\arch\x86_64", "-I$Root\kernel\process", "-I$Build")
$MemoryBoundaryTest = if ($env:LARATIVA_MEMORY_BOUNDARY_TEST) { $env:LARATIVA_MEMORY_BOUNDARY_TEST } else { '0' }
if ($MemoryBoundaryTest -notin @('0', '1')) { throw 'LARATIVA_MEMORY_BOUNDARY_TEST must be 0 or 1' }
if ($MemoryBoundaryTest -eq '1') { $Common += '-DLARATIVA_MEMORY_BOUNDARY_TEST=1' }
$RoomIsolationTest = if ($env:LARATIVA_ROOM_ISOLATION_TEST) { $env:LARATIVA_ROOM_ISOLATION_TEST } else { '0' }
if ($RoomIsolationTest -notin @('0', '1')) { throw 'LARATIVA_ROOM_ISOLATION_TEST must be 0 or 1' }
if ($RoomIsolationTest -eq '1') { $Common += '-DLARATIVA_ROOM_ISOLATION_TEST=1' }
$GuardedStackFaultTest = if ($env:LARATIVA_GUARDED_STACK_FAULT_TEST) { $env:LARATIVA_GUARDED_STACK_FAULT_TEST } else { '0' }
if ($GuardedStackFaultTest -notin @('0', '1')) { throw 'LARATIVA_GUARDED_STACK_FAULT_TEST must be 0 or 1' }
$GuardedStackFaultNegative = if ($env:LARATIVA_GUARDED_STACK_FAULT_NEGATIVE) { $env:LARATIVA_GUARDED_STACK_FAULT_NEGATIVE } else { '0' }
if ($GuardedStackFaultNegative -notin @('0', '1')) { throw 'LARATIVA_GUARDED_STACK_FAULT_NEGATIVE must be 0 or 1' }
if ($GuardedStackFaultNegative -eq '1' -and $GuardedStackFaultTest -ne '1') { throw 'LARATIVA_GUARDED_STACK_FAULT_NEGATIVE=1 requires LARATIVA_GUARDED_STACK_FAULT_TEST=1' }
if ($GuardedStackFaultTest -eq '1') { $Common += '-DLARATIVA_GUARDED_STACK_FAULT_TEST=1' }
if ($GuardedStackFaultNegative -eq '1') { $Common += '-DLARATIVA_GUARDED_STACK_FAULT_NEGATIVE=1' }
$IstFoundationTest = if ($env:LARATIVA_IST_FOUNDATION_TEST) { $env:LARATIVA_IST_FOUNDATION_TEST } else { '0' }
if ($IstFoundationTest -notin @('0', '1')) { throw 'LARATIVA_IST_FOUNDATION_TEST must be 0 or 1' }
$IstFoundationNegative = if ($env:LARATIVA_IST_FOUNDATION_NEGATIVE) { $env:LARATIVA_IST_FOUNDATION_NEGATIVE } else { '0' }
if ($IstFoundationNegative -notin @('0', '1')) { throw 'LARATIVA_IST_FOUNDATION_NEGATIVE must be 0 or 1' }
if ($IstFoundationNegative -eq '1' -and $IstFoundationTest -ne '1') { throw 'LARATIVA_IST_FOUNDATION_NEGATIVE=1 requires LARATIVA_IST_FOUNDATION_TEST=1' }
if ($IstFoundationTest -eq '1') { $Common += '-DLARATIVA_IST_FOUNDATION_TEST=1' }
if ($IstFoundationNegative -eq '1') { $Common += '-DLARATIVA_IST_FOUNDATION_NEGATIVE=1' }
$ActualStackOverflowTest = if ($env:LARATIVA_ACTUAL_STACK_OVERFLOW_TEST) { $env:LARATIVA_ACTUAL_STACK_OVERFLOW_TEST } else { '0' }
$ActualStackOverflowNegativeOtherOwner = if ($env:LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER) { $env:LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER } else { '0' }
$ActualStackOverflowNegativeHighGuard = if ($env:LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD) { $env:LARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD } else { '0' }
if ($ActualStackOverflowTest -notin @('0', '1') -or $ActualStackOverflowNegativeOtherOwner -notin @('0', '1') -or $ActualStackOverflowNegativeHighGuard -notin @('0', '1')) { throw 'Actual stack overflow test flags must be 0 or 1' }
if ($ActualStackOverflowTest -ne '1' -and ($ActualStackOverflowNegativeOtherOwner -eq '1' -or $ActualStackOverflowNegativeHighGuard -eq '1')) { throw 'Actual stack overflow negative variants require LARATIVA_ACTUAL_STACK_OVERFLOW_TEST=1' }
if ($ActualStackOverflowNegativeOtherOwner -eq '1' -and $ActualStackOverflowNegativeHighGuard -eq '1') { throw 'Actual stack overflow negative variants are mutually exclusive' }
if ($ActualStackOverflowTest -eq '1') { $Common += '-DLARATIVA_ACTUAL_STACK_OVERFLOW_TEST=1' }
if ($ActualStackOverflowNegativeOtherOwner -eq '1') { $Common += '-DLARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_OTHER_OWNER=1' }
if ($ActualStackOverflowNegativeHighGuard -eq '1') { $Common += '-DLARATIVA_ACTUAL_STACK_OVERFLOW_NEGATIVE_HIGH_GUARD=1' }
$ProcessReaperStress = if ($env:LARATIVA_ENABLE_PROCESS_REAPER_STRESS) { $env:LARATIVA_ENABLE_PROCESS_REAPER_STRESS } else { '0' }
if ($ProcessReaperStress -notin @('0', '1')) { throw 'LARATIVA_ENABLE_PROCESS_REAPER_STRESS must be 0 or 1' }
if ($ProcessReaperStress -eq '1') { $Common += '-DLARATIVA_ENABLE_PROCESS_REAPER_STRESS=1' }
$ElfLoaderSmoke = if ($env:LARATIVA_ELF_LOADER_SMOKE) { $env:LARATIVA_ELF_LOADER_SMOKE } else { '0' }
if ($ElfLoaderSmoke -notin @('0', '1')) { throw 'LARATIVA_ELF_LOADER_SMOKE must be 0 or 1' }
if ($ElfLoaderSmoke -eq '1') { $Common += '-DLARATIVA_ELF_LOADER_SMOKE=1' }
$LarafsElfRebootTest = if ($env:LARATIVA_LARAFS_ELF_REBOOT_TEST) { $env:LARATIVA_LARAFS_ELF_REBOOT_TEST } else { '0' }
if ($LarafsElfRebootTest -notin @('0', '1')) { throw 'LARATIVA_LARAFS_ELF_REBOOT_TEST must be 0 or 1' }
if ($LarafsElfRebootTest -eq '1' -and $ElfLoaderSmoke -ne '1') { throw 'LARATIVA_LARAFS_ELF_REBOOT_TEST=1 requires LARATIVA_ELF_LOADER_SMOKE=1' }
if ($LarafsElfRebootTest -eq '1') { $Common += '-DLARATIVA_LARAFS_ELF_REBOOT_TEST=1' }
$ElfLoaderFirst = if ($env:LARATIVA_ELF_LOADER_FIRST) { $env:LARATIVA_ELF_LOADER_FIRST } else { '0' }
if ($ElfLoaderFirst -notin @('0', '1')) { throw 'LARATIVA_ELF_LOADER_FIRST must be 0 or 1' }
if ($ElfLoaderFirst -eq '1' -and $ElfLoaderSmoke -ne '1') { throw 'LARATIVA_ELF_LOADER_FIRST=1 requires LARATIVA_ELF_LOADER_SMOKE=1' }
if ($ElfLoaderFirst -eq '1') { $Common += '-DLARATIVA_ELF_LOADER_FIRST=1' }
$ProcessReaperElfStress = if ($env:LARATIVA_PROCESS_REAPER_ELF_STRESS) { $env:LARATIVA_PROCESS_REAPER_ELF_STRESS } else { '0' }
if ($ProcessReaperElfStress -notin @('0', '1')) { throw 'LARATIVA_PROCESS_REAPER_ELF_STRESS must be 0 or 1' }
if ($ProcessReaperElfStress -eq '1' -and $ProcessReaperStress -ne '1') { throw 'LARATIVA_PROCESS_REAPER_ELF_STRESS=1 requires LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1' }
if ($ProcessReaperElfStress -eq '1') { $Common += '-DLARATIVA_PROCESS_REAPER_ELF_STRESS=1' }
$ClockValidationLong = if ($env:LARATIVA_CLOCK_VALIDATION_LONG) { $env:LARATIVA_CLOCK_VALIDATION_LONG } else { '0' }
if ($ClockValidationLong -notin @('0', '1')) { throw 'LARATIVA_CLOCK_VALIDATION_LONG must be 0 or 1' }
if ($ClockValidationLong -eq '1') { $Common += '-DLARATIVA_CLOCK_VALIDATION_LONG=1' }
$ReaperStressFast = if ($env:LARATIVA_REAPER_STRESS_FAST) { $env:LARATIVA_REAPER_STRESS_FAST } else { '0' }
if ($ReaperStressFast -notin @('0', '1')) { throw 'LARATIVA_REAPER_STRESS_FAST must be 0 or 1' }
if ($ReaperStressFast -eq '1' -and $ProcessReaperStress -ne '1') { throw 'LARATIVA_REAPER_STRESS_FAST=1 requires LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1' }
switch ($env:LARATIVA_NVME_FAULT_INJECTION) {
    'timeout' { $Common += '-DLARATIVA_NVME_TEST_INJECT_TIMEOUT=1' }
    'badcid' { $Common += '-DLARATIVA_NVME_TEST_INJECT_BAD_CID=1' }
    $null { }
    '' { }
    default { throw 'LARATIVA_NVME_FAULT_INJECTION must be empty, timeout, or badcid' }
}
if ($env:LARATIVA_TEST_IOAPIC_FAIL_IRQ1 -eq '1') { $Common += '-DLARATIVA_TEST_IOAPIC_FAIL_IRQ1=1' }
if ($env:LARATIVA_TEST_IOAPIC_FAIL_IRQ12 -eq '1') { $Common += '-DLARATIVA_TEST_IOAPIC_FAIL_IRQ12=1' }
if ($env:LARATIVA_TEST_H2_IRQ_FALLBACK -eq '1') { $Common += '-DLARATIVA_TEST_H2_IRQ_FALLBACK=1' }
if ($env:LARATIVA_LARAFS_REBOOT_TEST -eq '1') { $Common += '-DLARATIVA_LARAFS_REBOOT_TEST=1' }
$Sources = @(
    'boot\larativa_efi.c',
    'kernel\kernel.c',
    'kernel\arch\x86_64\gdt.c',
    'kernel\arch\x86_64\idt.c',
    'kernel\arch\x86_64\ist.c',
    'kernel\arch\x86_64\interrupts.c',
    'kernel\arch\x86_64\apic.c',
    'kernel\arch\x86_64\ioapic.c',
    'kernel\firmware\acpi.c',
    'kernel\bus\pci\pci.c',
    'kernel\drivers\storage\nvme.c',
    'kernel\drivers\usb\hid_boot.c',
    'kernel\drivers\usb\xhci_ring.c',
    'kernel\storage\block.c',
    'kernel\fs\larafs.c',
    'kernel\fs\tmpfs.c',
    'kernel\fs\vfs.c',
    'kernel\services\service.c',
    'kernel\gui\graphics.c',
    'kernel\gui\input.c',
    'kernel\gui\ps2.c',
    'kernel\gui\desktop.c',
    'kernel\net\net.c',
    'kernel\net\transport.c',
    'kernel\net\wifi_core.c',
    'kernel\audio\audio.c',
    'kernel\audio\ac97_bdl.c',
    'kernel\audio\mixer.c',
    'kernel\display\gpu.c',
    'kernel\browser\browser.c',
    'kernel\browser\browser_service.c',
    'kernel\diagnostics\hardware.c',
    'kernel\sched\scheduler.c',
    'kernel\syscall\syscall.c',
    'kernel\process\process.c',
    'kernel\process\elf64.c',
    'kernel\process\elf_vfs.c',
    'kernel\drivers\serial.c',
    'kernel\mm\phys.c',
    'kernel\mm\dma.c',
    'kernel\mm\vmm.c',
    'kernel\mm\guarded_stack.c',
    'kernel\mm\diagnostics.c',
    'kernel\mm\protect_image.c'
)
if ($MemoryBoundaryTest -eq '1') { $Sources += 'kernel\process\memory_boundary_tests.c' }
if ($RoomIsolationTest -eq '1') { $Sources += 'kernel\process\room_isolation_tests.c' }
if ($ActualStackOverflowTest -eq '1') { $Sources += 'kernel\mm\actual_stack_overflow_test.c' }
if ($ElfLoaderSmoke -eq '1') {
    & python (Join-Path $Root 'tools\generate_elf_smoke_image.py') `
        --binary-output (Join-Path $Build 'ELF_SMOKE_IMAGE.ELF') `
        --c-output (Join-Path $Build 'elf_smoke_image.c')
    if ($LASTEXITCODE -ne 0) { throw 'ELF smoke image generation failed' }
    $Sources += 'build\elf_smoke_image.c'
}
if ($ProcessReaperElfStress -eq '1') {
    & python (Join-Path $Root 'tools\generate_elf_reaper_image.py') --output-dir $Build
    if ($LASTEXITCODE -ne 0) { throw 'ELF reaper image generation failed' }
    $Sources += 'build\elf_reaper_image.c'
}
$Objects = @()
foreach ($Source in $Sources) {
    $Input = Join-Path $Root $Source
    $ObjectName = (($Source -replace '[\\/]', '_') -replace '\.c$', '.obj')
    $Object = Join-Path $Build $ObjectName
    & $Clang @Common -c $Input -o $Object
    if ($LASTEXITCODE -ne 0) { throw "clang compile failed: $Source" }
    $Objects += $Object
}

$AssemblySources = @(
    'kernel\arch\x86_64\descriptor_load.S',
    'kernel\arch\x86_64\interrupt_stubs.S'
)
if ($MemoryBoundaryTest -eq '1') { $AssemblySources += 'kernel\process\memory_boundary_test.S' }
if ($GuardedStackFaultTest -eq '1') { $AssemblySources += 'kernel\mm\guarded_stack_fault.S' }
if ($IstFoundationTest -eq '1') { $AssemblySources += 'kernel\arch\x86_64\ist_probe.S' }
if ($ActualStackOverflowTest -eq '1') { $AssemblySources += 'kernel\mm\actual_stack_overflow_probe.S' }
if ($RoomIsolationTest -eq '1') { $AssemblySources += 'kernel\process\room_isolation_test.S' }
foreach ($Source in $AssemblySources) {
    $Input = Join-Path $Root $Source
    $ObjectName = (($Source -replace '[\\/]', '_') -replace '\.S$', '.obj')
    $Object = Join-Path $Build $ObjectName
    & $Clang --target=x86_64-pc-win32-coff -c $Input -o $Object
    if ($LASTEXITCODE -ne 0) { throw "assembler failed: $Source" }
    $Objects += $Object
}

$UserDemoVariant = if ($env:LARATIVA_USER_DEMO_VARIANT) { $env:LARATIVA_USER_DEMO_VARIANT } else { '1' }
if ($UserDemoVariant -notin @('1', '2', '3')) { throw 'LARATIVA_USER_DEMO_VARIANT must be 1, 2, or 3' }
$UserDemoInput = Join-Path $Root 'kernel\process\user_demo.S'
$UserDemoObject = Join-Path $Build 'kernel_process_user_demo.obj'
$UserDemoDefines = @(
    "-DLARATIVA_USER_DEMO_VARIANT=$UserDemoVariant",
    "-DLARATIVA_REAPER_STRESS_FAST=$ReaperStressFast"
)
if ($ProcessReaperStress -eq '1') { $UserDemoDefines += '-DLARATIVA_ENABLE_PROCESS_REAPER_STRESS=1' }
& $Clang --target=x86_64-pc-win32-coff @UserDemoDefines -c $UserDemoInput -o $UserDemoObject
if ($LASTEXITCODE -ne 0) { throw 'assembler failed: kernel\process\user_demo.S' }
$Objects += $UserDemoObject

$Efi = Join-Path $Build 'BOOTX64.EFI'
$MapFile = Join-Path $Build 'BOOTX64.map'
& $Linker /Brepro /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:$Efi "/map:$MapFile" $Objects
if ($LASTEXITCODE -ne 0) { throw 'lld-link failed' }

Write-Host "Built: $Efi" -ForegroundColor Green
Write-Host "Built M9-M14 foundations; ring-3 demo variant=$UserDemoVariant (1=yield, 2=loop, 3=zero-rsp). Runtime validation remains a separate gate." -ForegroundColor Green
$ToolchainLines = @(
    'project-version: 0.10.11',
    "clang: $((& $Clang --version | Select-Object -First 1))",
    "lld-link: $((& $Linker --version | Select-Object -First 1))",
    'target: x86_64-pc-win32-coff',
    'reproducible-link: /Brepro',
    'compiler-target: x86_64-pc-win32-coff',
    "host-kernel: Windows $([Environment]::OSVersion.Version)",
    "user-demo-variant: $UserDemoVariant",
    "reaper-stress-fast: $ReaperStressFast",
    "clock-validation-long: $ClockValidationLong",
    "elf-loader-smoke: $ElfLoaderSmoke",
    "memory-boundary-test: $MemoryBoundaryTest",
    "room-isolation-test: $RoomIsolationTest",
    "guarded-stack-fault-test: $GuardedStackFaultTest",
    "guarded-stack-fault-negative: $GuardedStackFaultNegative",
    "ist-foundation-test: $IstFoundationTest",
    "ist-foundation-negative: $IstFoundationNegative",
    "actual-stack-overflow-test: $ActualStackOverflowTest",
    "actual-stack-overflow-negative-other-owner: $ActualStackOverflowNegativeOtherOwner",
    "actual-stack-overflow-negative-high-guard: $ActualStackOverflowNegativeHighGuard",
    "larafs-elf-reboot-test: $LarafsElfRebootTest",
    "elf-loader-first: $ElfLoaderFirst",
    "process-reaper-elf-stress: $ProcessReaperElfStress",
    'max-scheduler-tasks: 32'
)
$ToolchainLines | Set-Content -Encoding ascii (Join-Path $Build 'TOOLCHAIN.txt')
$UsbEfi = Join-Path $Root 'boot_usb\EFI\BOOT\BOOTX64.EFI'
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $UsbEfi) | Out-Null
Copy-Item -Force $Efi $UsbEfi
$HashBuild = (Get-FileHash -Algorithm SHA256 $Efi).Hash.ToLowerInvariant()
$HashUsb = (Get-FileHash -Algorithm SHA256 $UsbEfi).Hash.ToLowerInvariant()
@("$HashBuild  build/BOOTX64.EFI", "$HashUsb  boot_usb/EFI/BOOT/BOOTX64.EFI") |
    Set-Content -Encoding ascii (Join-Path $Build 'SHA256SUMS.txt')
Write-Host 'Runtime validation still requires a UEFI VM (QEMU + OVMF).' -ForegroundColor Yellow
