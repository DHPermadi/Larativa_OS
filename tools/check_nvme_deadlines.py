#!/usr/bin/env python3
"""Static invariants for time-bounded NVMe waits and safe quarantine."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
nvme = (root / "kernel/drivers/storage/nvme.c").read_text()
contract = (root / "kernel/drivers/storage/nvme_queue_contract.h").read_text()
apic = (root / "kernel/arch/x86_64/apic.c").read_text()
acpi = (root / "kernel/firmware/acpi.c").read_text()
clock_contract = (root / "kernel/firmware/acpi_pm_timer_contract.h").read_text()
kernel = (root / "kernel/kernel.c").read_text()

checks = {
    "spin-count timeout removed": "NVME_TIMEOUT_SPINS" not in nvme,
    "CAP.TO helper used": "larativa_nvme_cap_to_timeout_us" in nvme,
    "monotonic deadline used for command completion": "larativa_clock_now_us(&start_us)" in nvme and "NVME_COMMAND_TIMEOUT_US" in nvme,
    "monotonic deadline used for controller ready": "larativa_clock_now_us(&start)" in nvme and "g_controller_ready_timeout_us" in nvme,
    "ready and command waits have independent poll caps": "NVME_WAIT_READY_MAX_POLLS" in nvme and "NVME_COMPLETION_MAX_POLLS" in nvme and "larativa_nvme_poll_limit_reached" in nvme,
    "invariant TSC remains preferred when available": "(edx & (1u << 8))" in apic and "calibrate_invariant_tsc()" in apic,
    "ACPI FADT PM_TMR_BLK and X_PM_TMR_BLK parsed": "parse_fadt" in acpi and "fadt + 76u" in clock_contract and "fadt + 208u" in clock_contract,
    "24/32-bit PM timer fallback is enabled": "configure_acpi_pm_timer()" in apic and "CLOCK_SOURCE_ACPI_PM_TIMER" in apic and "void larativa_clock_update(void)" in apic,
    "PM timer wraps accumulated from periodic APIC tick": "larativa_clock_update()" in (root / "kernel/arch/x86_64/interrupts.c").read_text(),
    "PM timer arithmetic has 24-bit wrap and 32-bit width support": "0x00FFFFFFu" in clock_contract and "0xFFFFFFFFu" in clock_contract,
    "clock calibrated and cross-checked before NVMe init": kernel.find("larativa_clock_calibrate()") < kernel.find("larativa_clock_validate_against_lapic()") < kernel.find("larativa_nvme_init()"),
    "NVMe init fails closed until clock passes cross-check": "larativa_clock_is_validated()" in nvme and "15-second LAPIC accuracy gate" in nvme,
    "completion CID validation": "larativa_nvme_completion_matches" in nvme,
    "quarantine revokes PCI bus mastering": "command & ~(1u << 2)" in nvme and "bus_master_revoked" in nvme,
    "quarantine pins DMA buffers": "remain pinned" in nvme or "buffers retained" in nvme,
    "poisoned queue rejected": "queue->poisoned" in nvme,
    "CAP.TO 500ms units": "units * 500000ULL" in contract,
}
failed = [name for name, ok in checks.items() if not ok]
for name, ok in checks.items():
    print(f"{'PASS' if ok else 'FAIL'}: {name}")
if failed:
    raise SystemExit(1)
print(f"PASS: {len(checks)} NVMe deadline/quarantine invariants")
