#!/usr/bin/env python3
"""Check test-only actual stack-overflow probe isolation from the default EFI."""
from pathlib import Path
import sys

if len(sys.argv) != 5:
    raise SystemExit("usage: check_actual_stack_overflow_builds.py DEFAULT_EFI DEFAULT_MAP TEST_EFI TEST_MAP")
default_efi, default_map, test_efi, test_map = map(Path, sys.argv[1:])
for path in (default_efi, default_map, test_efi, test_map):
    if not path.is_file():
        raise SystemExit(f"FAIL: missing build evidence: {path}")

default_bytes = default_efi.read_bytes()
test_bytes = test_efi.read_bytes()
default_symbols = default_map.read_text(errors="replace")
test_symbols = test_map.read_text(errors="replace")

test_symbols_required = (
    "larativa_actual_stack_overflow_test_prepare",
    "larativa_actual_stack_overflow_recurse",
    "larativa_actual_stack_overflow_probe_fault",
)
for symbol in test_symbols_required:
    if symbol in default_symbols:
        raise SystemExit(f"FAIL: test-only probe symbol leaked into default EFI map: {symbol}")
    if symbol not in test_symbols:
        raise SystemExit(f"FAIL: test-only probe symbol missing from test EFI map: {symbol}")

markers = (
    b"stack-overflow-probe",
    b"STACK_OVERFLOW_PROBE_ARMED",
    b"STACK_OVERFLOW_ACCOUNTING",
    b"ACTUAL_STACK_OVERFLOW_DETECTED",
    b"ACTUAL_STACK_OVERFLOW_FAIL_CLOSED",
)
for marker in markers:
    if marker in default_bytes:
        raise SystemExit(f"FAIL: test-only marker/name leaked into default EFI: {marker.decode()}")
for marker in markers:
    if marker not in test_bytes:
        raise SystemExit(f"FAIL: test EFI is missing expected marker/name: {marker.decode()}")

if "actual_stack_overflow_test.c" in default_symbols or "actual_stack_overflow_probe.S" in default_symbols:
    raise SystemExit("FAIL: test-only overflow source appears in default EFI map")
print("PASS: default EFI excludes the overflow task/probe/markers; opt-in test EFI includes them")
