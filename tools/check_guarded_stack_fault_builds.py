#!/usr/bin/env python3
"""Verify test-only M3 and IST test probes/recovery are absent from default EFI."""
from pathlib import Path
import sys
if len(sys.argv) != 5:
    raise SystemExit("usage: checker DEFAULT_EFI DEFAULT_MAP TEST_EFI TEST_MAP")
default_efi, default_map, test_efi, test_map = map(Path, sys.argv[1:])
for path in (default_efi, default_map, test_efi, test_map):
    if not path.is_file():
        raise SystemExit(f"FAIL: missing build evidence: {path}")
default_bytes, test_bytes = default_efi.read_bytes(), test_efi.read_bytes()
default_symbols = default_map.read_text(errors="replace")
test_symbols = test_map.read_text(errors="replace")
symbols = ("larativa_guarded_stack_fault_try_recover", "larativa_phys_active_tag_count",
           "larativa_guarded_stack_probe_low_fault",
           "larativa_guarded_stack_probe_high_fault",
           "larativa_ist_foundation_test", "larativa_ist_foundation_try_recover",
           "larativa_ist_pf_probe_fault")
for symbol in symbols:
    if symbol in default_symbols:
        raise SystemExit(f"FAIL: test-only symbol leaked into default EFI map: {symbol}")
    if symbol not in test_symbols:
        raise SystemExit(f"FAIL: test-only symbol absent from test EFI map: {symbol}")
markers = (b"M3_GUARDED_STACK_LOW_FAULT", b"M3_GUARDED_STACK_HIGH_FAULT",
           b"M3_GUARDED_STACK_ACCEPTANCE", b"IST_FOUNDATION_CONFIG",
           b"IST_FOUNDATION_PF_SWITCH", b"IST_FOUNDATION_RECOVERY",
           b"IST_FOUNDATION_ACCEPTANCE")
if any(x in default_bytes for x in markers):
    raise SystemExit("FAIL: guarded-stack test marker leaked into default EFI")
if not all(x in test_bytes for x in markers):
    raise SystemExit("FAIL: guarded-stack markers missing from test EFI")
print("PASS: default EFI excludes guarded-stack recovery/probes; test EFI contains them")
