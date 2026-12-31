#!/usr/bin/env python3
from pathlib import Path
root = Path(__file__).resolve().parents[1]
apic = (root / "kernel/arch/x86_64/apic.c").read_text()
acpi = (root / "kernel/firmware/acpi.c").read_text()
header = (root / "kernel/firmware/acpi.h").read_text()
contract = (root / "kernel/firmware/acpi_pm_timer_contract.h").read_text()
irq = (root / "kernel/arch/x86_64/interrupts.c").read_text()
clock_contract = (root / "kernel/arch/x86_64/clock_validation_contract.h").read_text()
clock_runner = (root / "tools/run_clock_accuracy_qemu.sh").read_text()
nvme = (root / "kernel/drivers/storage/nvme.c").read_text()
kernel = (root / "kernel/kernel.c").read_text()
checks = {
    "ACPI info exposes PM timer port and counter width": all(x in header for x in ("has_pm_timer", "pm_timer_port", "pm_timer_width")),
    "FADT flags, not GAS bit_width, determine 24/32-bit counter resolution": "uint8_t width = (flags & (1u << 8)) ? 32u : 24u" in contract and "width = gas_width" not in contract,
    "X_PM_TMR_BLK is a 32-bit System-I/O register access": "address_space == 1u" in contract and "gas_width == 32u" in contract and "bit_offset == 0u" in contract,
    "PM timer uses three-read stable sampling": "read_pm_timer_stable" in apic and all(x in apic for x in ("first = larativa_in32", "second = larativa_in32", "third = larativa_in32")),
    "PM timer triple sample is wrap-aware and bounded": "larativa_acpi_pm_timer_stable_sample" in contract and "LARATIVA_ACPI_PM_TIMER_MAX_SAMPLE_DELTA" in contract,
    "TSC preferred, PM timer fallback": "calibrate_invariant_tsc()" in apic and "configure_acpi_pm_timer()" in apic,
    "clock gate retries up to three independent measurements": "LARATIVA_CLOCK_VALIDATION_MAX_ATTEMPTS 3u" in clock_contract and "for (attempt = 1u; attempt <= LARATIVA_CLOCK_VALIDATION_MAX_ATTEMPTS; ++attempt)" in apic and "LARATIVA_CLOCK_ATTEMPT_RETRY" in apic,
    "15-second clock QEMU runner allows time for three independent attempts": 'CLOCK_QEMU_RUN_SECONDS:-75' in clock_runner and "CLOCK_ATTEMPT_COUNT" in clock_runner,
    "every clock attempt logs its ordinal, measurement and outcome": "[CLOCK-CHECK] attempt=" in apic and "result=" in apic and "elapsed_us=" in apic and "lapic_ticks=" in apic,
    "NVMe is disabled only after all clock attempts are exhausted": "Clock accuracy gate failed after all three attempts; NVMe disabled." in apic and "g_clock_ready = false" in apic[apic.find("bool larativa_clock_validate_against_lapic"):apic.find("bool larativa_lapic_uses_x2apic")],
    "normal boot clock gate uses one second per attempt": "LARATIVA_CLOCK_VALIDATION_REQUIRED_TICKS 100ULL" in clock_contract,
    "long runtime clock test uses fifteen seconds": "LARATIVA_CLOCK_VALIDATION_REQUIRED_TICKS 1500ULL" in clock_contract,
    "clock gate has monotonic deadline and a hard spin ceiling": "LARATIVA_CLOCK_VALIDATION_MAX_SPINS" in apic and "LARATIVA_CLOCK_VALIDATION_MAX_ELAPSED_US" in apic,
    "clock gate never HLTs while waiting for its own timer IRQ": "larativa_hlt()" not in apic[apic.find("bool larativa_clock_validate_against_lapic"):apic.find("bool larativa_lapic_uses_x2apic")],
    "NVMe loops include an independent poll-limit failsafe": "NVME_WAIT_READY_MAX_POLLS" in nvme and "NVME_COMPLETION_MAX_POLLS" in nvme,
    "clock must pass accuracy gate before NVMe init": "larativa_clock_validate_against_lapic()" in kernel and "larativa_clock_is_validated()" in nvme,
    "APIC timer ticks update clock cross-check and PM wrap accumulator": "larativa_clock_update()" in irq and "++g_lapic_observed_ticks" in apic,
    "APIC clock port log does not double-prefix 0x": 'System-I/O port 0x"' not in apic,
    "ACPI PM timer log does not double-prefix 0x": 'System-I/O port 0x"' not in acpi,
}
for name, ok in checks.items(): print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "ACPI PM timer clock contract failed"
