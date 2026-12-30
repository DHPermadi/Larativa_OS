#!/usr/bin/env python3
from pathlib import Path
root = Path(__file__).resolve().parents[1]
sh = (root / "build.sh").read_text()
ps = (root / "build.ps1").read_text()
asm = (root / "kernel/process/user_demo.S").read_text()
checks = {
    "Linux build rejects fast demo outside process-reaper stress mode": 'REAPER_STRESS_FAST" == "1" && "$PROCESS_REAPER_STRESS" != "1"' in sh,
    "Windows build rejects fast demo outside process-reaper stress mode": "requires LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1" in ps,
    "Assembly rejects fast demo outside stress mode": "LARATIVA_REAPER_STRESS_FAST == 1 && LARATIVA_ENABLE_PROCESS_REAPER_STRESS != 1" in asm,
    "normal user demo preserves 16 cooperative yields": "movl $16, %ecx" in asm,
}
for name, ok in checks.items(): print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "reaper stress-mode isolation failed"
