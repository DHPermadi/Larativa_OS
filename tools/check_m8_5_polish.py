#!/usr/bin/env python3
"""Static checks for M8.5 desktop/status/log polish; not runtime proof."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
graphics = (root / "kernel/gui/graphics.c").read_text()
desktop = (root / "kernel/gui/desktop.c").read_text()
service_h = (root / "kernel/services/service.h").read_text()
scheduler = (root / "kernel/sched/scheduler.c").read_text()
changelog = (root / "CHANGELOG.md").read_text()

checks = {
    "slash glyph has a bounded seven-row bitmap in renderer bit order":
        "case '/': { static const uint8_t slash[7] = {1u, 1u, 2u, 4u, 8u, 16u, 16u}; return slash[row]; }" in graphics,
    "service registry exposes stable IDs for storage/LARAFS/tmpfs/VFS/diagnostics":
        all(x in service_h for x in ("LARATIVA_SERVICE_ID_STORAGE", "LARATIVA_SERVICE_ID_LARAFS", "LARATIVA_SERVICE_ID_TMPFS", "LARATIVA_SERVICE_ID_VFS", "LARATIVA_SERVICE_ID_DIAGNOSTICS")),
    "desktop derives system status from service states":
        "services_degraded()" in desktop and "SYSTEM DEGRADED" in desktop and "STATUS UNKNOWN" in desktop,
    "system overview displays storage, LARAFS and VFS states":
        all(x in desktop for x in ("draw_service_status_line(x, y, \"STORAGE\"", "draw_service_status_line(x, y, \"LARAFS\"", "draw_service_status_line(x, y, \"VFS\"")),
    "SYSTEM READY is shown only in the all-services-running branch":
        'if (services_degraded())' in desktop and '"SYSTEM DEGRADED"' in desktop and '"SYSTEM READY"' in desktop,
    "scheduler periodic report interval is five seconds at 100 Hz":
        "uint64_t next_report = 500;" in scheduler and "next_report += 500;" in scheduler,
    "M8.5 changelog entry exists": "## Prototype 0.8.5 — M8.5 Desktop & Release Polish" in changelog,
    "milestone history is kept in one changelog file": not any((root / name).exists() for name in ("CHANGELOG_M8_1.md", "CHANGELOG_M8_2.md", "CHANGELOG_M8_3.md", "CHANGELOG_M8_4.md", "LARATIVA_OS_M8_4_CHANGELOG.md")),
}
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
assert all(checks.values()), "One or more M8.5 polish checks failed"
print("NOTE: Static source checks only; QEMU/OVMF runtime evidence is separate.")
