# LARATIVA OS 0.10.2 — Release Status

## Summary

The ELF reaper stress baseline contamination found in review is fixed in source. Boot-created process ownership records are drained before warm-up; warm-up must be reaped before free-page baseline capture. The multi-page stress ELF performs per-child initialized-data, two-page BSS, write/readback, syscall-yield preservation and exit checks.

## Locally verified

- `bash tests/run_host_tests.sh`: PASS.
- `bash tools/analyze_m9_m14.sh`: PASS, 19 translation units, no diagnostics.
- `python3 tools/check_reaper_baseline.py`: PASS, 10 checks.
- `python3 tools/check_build_source_parity.py`: PASS, 47/47 source paths, flags and feature gates.
- Default EFI, first-ELF EFI, and ELF-reaper stress EFI: all compile successfully.
- After specialized builds, the default EFI was rebuilt and compared byte-for-byte with the initial default EFI: identical.
- Linux shell syntax checks for release and stress runners: PASS.

`bash tools/validate.sh` was attempted as a single combined command. It emitted PASS for the source/static checks and host tests but the workspace command limit terminated the combined invocation before its final exit status. Host tests and analyzer were run separately and completed successfully.

## Runtime status

The exact first-ELF and ELF-reaper QEMU runners were attempted. Both exited with code 2 because `qemu-system-x86_64` is not installed or in PATH. OVMF is also not present. The full release orchestrator was attempted but hit the workspace command limit during validation before runtime stages. Therefore **no 0.10.2 QEMU/OVMF runtime PASS is claimed from this workspace**.

Previous Claude 0.10.1 runtime results are external reports and do not constitute runtime proof for the 0.10.2 binary.

## Intentional capacity

- 32 total scheduler task slots.
- Maximum 16 concurrent user processes, matching the process ownership record table and VMM user-root registry.
- The 1,000-cycle reaper test is sequential.
- Simultaneous 16-process saturation, process-fault stress and concurrent ELF children remain unverified.

## Artifact identities

Toolchain for the three local EFI candidates: Swift Clang 17.0.0 / LLD 17.0.0, `x86_64-pc-win32-coff`, `/Brepro`. Cross-toolchain hashes are not expected to match.

- Default EFI: `2a807627858663758c100197cef443370a440d24c1f9f3164b827cbbcecb156e` (139,264 bytes).
- First-ELF EFI: `477961d0a91d34bf90caa29ab8417b41f32a7cec8b0d45de1af96a60111d3b01` (147,968 bytes).
- ELF-reaper stress EFI: `9b70a75b25826c76fb9aa128bae5179ace98d5ca4c017b1b5fa5eab86b8bf86f` (158,720 bytes).

## Release decision

Source/host/static validation is complete for this patch. Runtime acceptance remains pending exact-commit QEMU + OVMF testing. Keep ELF loader scope unchanged until the packaged stress EFI and inherited runtime gates pass.
