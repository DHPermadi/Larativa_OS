# Analyzer status

- Targeted Clang Static Analyzer for the changed kernel unit `kernel/arch/x86_64/apic.c`: PASS.
- Full `bash tools/analyze_m9_m14.sh`: attempted; the workspace invocation timed out after reporting PASS for the first five translation units. It did not produce a final aggregate result, so full 19-unit analyzer status is INCOMPLETE, not PASS.
