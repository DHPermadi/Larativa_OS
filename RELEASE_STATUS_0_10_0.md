# LARATIVA OS Prototype 0.10.0 — Release Status

## Implemented in source

- Bounded static PIC ELF64 AMD64 `ET_DYN` loader; no dynamic linking, relocations, `ET_EXEC`, TLS, or general Linux ELF ABI.
- Strict ELF metadata/file/segment/overflow/alignment/user-range validation, page-overlap and W^X rejection, executable file-backed entry requirement.
- Per-segment RX and RW/NX page mappings, zero-before-copy for BSS, RW/NX stack with unmapped guard page, per-page ownership and rollback.
- Generated optional CPL3 ELF smoke fixture that checks RX/RW mapping and a two-page zeroed BSS range.
- Normal boot clock validation at 100 LAPIC ticks (~1 second); dedicated 1,500-tick (~15-second) clock accuracy test. Both are bounded and avoid an unbounded HLT wait.
- CI workflow pins upstream Clang/LLD 17.0.6 and runs the complete QEMU/OVMF release gate after checkout.

## Local verification

- `bash build.sh`: PASS; default EFI 139,264 bytes.
- Separate `LARATIVA_ELF_LOADER_SMOKE=1 bash build.sh`: PASS; smoke EFI 147,968 bytes.
- Default build was restored afterward; default EFI hash matched two previous default builds and the USB boot copy.
- `bash tools/validate.sh`: PASS; source/static checks and host regression suite.
- `bash tools/analyze_m9_m14.sh`: PASS; 19 translation units, no diagnostics.
- `python3 tools/check_build_source_parity.py`: PASS; 46/46 C/ASM source paths match between Linux and Windows scripts.
- `python3 tools/check_runtime_fault_gates.py`: PASS; 18 runtime/fault/persistence/ELF gate contracts.
- `python3 tools/check_elf64_loader.py`: PASS; bounded static PIC ET_DYN loader contract.
- Shell and Python syntax checks: PASS.

## Runtime status

QEMU/OVMF are not installed in the local workspace. `tools/run_elf64_loader_qemu.sh` was attempted and exited 2 with `qemu-system-x86_64 is not installed or not in PATH`. No serial log exists. Therefore no 0.10.0 boot, ring-3 ELF execution, scheduler, reaper, NVMe fault-injection, or LaraFS QEMU persistence PASS is claimed locally.

The GitHub Actions workflow `.github/workflows/larativa-0-10-runtime.yml` pins Clang/LLD 17.0.6, installs QEMU/OVMF, and invokes `tools/validate_release_0_10.sh`. It has not been pushed or triggered. The official CI hash must come from the exact CI artifact and its `build/TOOLCHAIN.txt`; the local hash below is tied to Swift Clang/LLD 17.0.0.

## Local EFI hashes

Default EFI SHA-256: `8ce5d72b94d8aa063dc3ef02f5eb3856954908d55ab477e0c4a9ac89e86f51da`

ELF smoke EFI SHA-256: `0d679b2274449dca36dd139ca9640681de2b4e16be5f65b2d349982298671838`

## Restrictions / remaining gates

- Loader supports only static PIC `ET_DYN` and is not a general ELF loader.
- QEMU+OVMF must execute the exact smoke EFI and produce the required user-mode PASS marker before runtime acceptance.
- Reaper must be extended to multi-page images, concurrent children, fault exits, and failures during load before broadening ELF support.
- PowerShell build, physical hardware, SMP, IOMMU domain mapping, and power-loss recovery are untested.
- NVMe writes remain disabled by default. Use disposable virtual disks only; LaraFS v1 has no journal/COW or power-loss recovery.
