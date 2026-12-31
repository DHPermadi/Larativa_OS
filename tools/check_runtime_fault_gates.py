#!/usr/bin/env python3
"""Check that release CI and QEMU runners require the runtime acceptance gates."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
nvme = (root / "kernel/drivers/storage/nvme.c").read_text()
ioapic = (root / "kernel/arch/x86_64/ioapic.c").read_text()
desktop = (root / "kernel/gui/desktop.c").read_text()
kernel = (root / "kernel/kernel.c").read_text()
h2_runner = (root / "tools/run_h2_irq_fallback_qemu.sh").read_text()
release_gate = (root / "tools/validate_release_0_10.sh").read_text()
workflow = (root / ".github/workflows/larativa-0-10-5-runtime.yml").read_text()
checks = {
    "H1 timeout injection occurs only on I/O queue after doorbell": "queue == &g_io_queue" in nvme and "test-injected completion timeout" in nvme,
    "H1 bad-CID injection reaches real completion validation": "LARATIVA_NVME_TEST_INJECT_BAD_CID" in nvme and "copied.command_id = larativa_nvme_next_command_id(command_id)" in nvme,
    "H1 acceptance requires controller quarantine and bus-master revoke": "g_quarantined && g_io_queue.poisoned && master_disabled" in nvme,
    "H1 tests are invoked in test builds after NVMe initialization": "larativa_nvme_fault_injection_test()" in kernel,
    "H2 can inject IRQ1 route failure": "LARATIVA_TEST_IOAPIC_FAIL_IRQ1" in ioapic,
    "H2 can inject IRQ12 route failure": "LARATIVA_TEST_IOAPIC_FAIL_IRQ12" in ioapic,
    "H2 F3 event emits a polling fallback marker": "H2 desktop received F3 through PS/2 polling fallback" in desktop,
    "QEMU runner covers H1 timeout and bad CID": "for mode in timeout badcid" in (root / "tools/run_h1_nvme_fault_qemu.sh").read_text(),
    "H1 runner initializes and observes its clock marker": "CLOCK_FOUND=0" in (root / "tools/run_h1_nvme_fault_qemu.sh").read_text() and "CLOCK_FOUND=1" in (root / "tools/run_h1_nvme_fault_qemu.sh").read_text(),
    "QEMU runner covers H2 all, keyboard-only and mouse-only": "for mode in all keyboard mouse" in h2_runner,
    "H2 runner requires injected IRQ route failure markers": "EXPECTED_MARKERS" in h2_runner and "Injected I/O APIC route failure for ISA IRQ1" in h2_runner and "Injected I/O APIC route failure for ISA IRQ12" in h2_runner,
    "release gate invokes baseline, ring3, reaper, H1, H2, persistence, first-ELF and ELF-reaper QEMU suites": all(x in release_gate for x in ("run_m8_4_qemu.sh", "run_m10_ring3_qemu.sh", "run_process_reaper_qemu.sh", "run_h1_nvme_fault_qemu.sh", "run_h2_irq_fallback_qemu.sh", "run_larafs_reboot_persistence_qemu.sh", "run_elf64_loader_qemu.sh", "run_larafs_elf_reboot_qemu.sh", "run_elf_reaper_stress_qemu.sh")),
    "release gate requires dedicated long clock accuracy run": "run_clock_accuracy_qemu.sh" in release_gate,
    "GitHub Actions pins Clang/LLD 17.0.6, installs QEMU/OVMF and runs exact release gate": "qemu-system-x86" in workflow and "ovmf" in workflow and "validate_release_0_10.sh" in workflow and "17.0.6" in workflow,
    "LARAFS persistence test writes existing file and restores read-only": "larativa_larafs_write(\"/README.txt\"" in kernel and "larativa_block_set_write_enabled(false)" in kernel,
    "LARAFS persistence test separates first and second boot markers": "LARAFS persistence phase 1 written" in kernel and "LARAFS reboot persistence marker read back" in kernel,
    "QEMU persistence runner reuses same disposable disk": 'IMAGE="$OUT/larafs-persistent-test.img"' in (root / "tools/run_larafs_reboot_persistence_qemu.sh").read_text(),
    "ELF runner builds smoke as first user process and requires execution marker": "LARATIVA_ELF_LOADER_FIRST=1" in (root / "tools/run_elf64_loader_qemu.sh").read_text() and "ELF loader first-user-process gate active" in (root / "tools/run_elf64_loader_qemu.sh").read_text() and "ELF64 loader PASS: RX/RW mappings and zeroed BSS verified" in (root / "tools/run_elf64_loader_qemu.sh").read_text(),
    "ELF reaper runner stress-tests 1000 multi-page static ELF processes": "LARATIVA_PROCESS_REAPER_ELF_STRESS=1" in (root / "tools/run_elf_reaper_stress_qemu.sh").read_text() and "ELF process reaper: 1000 create/exit cycles" in (root / "tools/run_elf_reaper_stress_qemu.sh").read_text(),
    "LaraFS ELF reboot runner is part of the release gate": "run_larafs_elf_reboot_qemu.sh" in release_gate and "run_boot first" in (root / "tools/run_larafs_elf_reboot_qemu.sh").read_text() and "run_boot second" in (root / "tools/run_larafs_elf_reboot_qemu.sh").read_text(),
}
failed = []
for name, ok in checks.items():
    print(f"{'PASS' if ok else 'FAIL'}: {name}")
    if not ok:
        failed.append(name)
if failed:
    raise SystemExit(1)
print(f"PASS: {len(checks)} runtime fault/persistence/ELF gate contracts")

clock_marker = "[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent."
for script in (
    "run_m8_4_qemu.sh", "run_m10_ring3_qemu.sh", "run_process_reaper_qemu.sh",
    "run_h1_nvme_fault_qemu.sh", "run_h2_irq_fallback_qemu.sh",
    "run_larafs_reboot_persistence_qemu.sh", "run_elf64_loader_qemu.sh", "run_larafs_elf_reboot_qemu.sh", "run_elf_reaper_stress_qemu.sh",
):
    content = (root / "tools" / script).read_text()
    assert clock_marker in content, f"{script} must require the one-second boot clock marker"
long_clock = (root / "tools/run_clock_accuracy_qemu.sh").read_text()
assert "LARATIVA_CLOCK_VALIDATION_LONG=1" in long_clock and "lapic_ticks" in long_clock
print("PASS: all QEMU boot suites require normal clock validation; dedicated 15-second clock test is configured")
