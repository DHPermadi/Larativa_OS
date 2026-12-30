$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Checks = @(
    'tools\check_efi.py',
    'tools\check_kernel_core.py',
    'tools\check_memory_manager.py',
    'tools\check_scheduler_apic.py',
    'tools\check_m5_device_discovery.py',
    'tools\check_m6_filesystem_services.py',
    'tools\check_m7_native_gui.py',
    'tools\check_m8_platform.py'
)
foreach ($Check in $Checks) {
    & python (Join-Path $Root $Check)
    if ($LASTEXITCODE -ne 0) { throw "Validation failed: $Check" }
}
Write-Host 'LARATIVA static validation complete. UEFI VM/runtime testing is still required.' -ForegroundColor Green
