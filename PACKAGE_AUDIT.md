# LARATIVA OS Prototype 0.9.4 — Source Package Audit

- Scope: ACPI PM timer counter-width correction, stable triple sampling, 15-second LAPIC accuracy gate, independent NVMe poll ceilings, reaper stress-mode guard, H1 runner marker tracking, and LLVM/QEMU/OVMF CI acceptance.
- Source archive includes UEFI boot source, kernel source, tests, validators, six QEMU/OVMF runtime runners, build scripts, CI workflow and documentation.
- Source archive excludes `.git`, generated `build/` outputs, object/map files and generated EFI copies. Exact EFI and Git bundle are distributed separately.
- A single root `CHANGELOG.md` maintains milestone history.
- Linux/Windows build scripts share the same 44 C/ASM source list. Windows PowerShell build was not executed in this Linux workspace.
- `bash build.sh` PASS; `bash tools/validate.sh` PASS, including all host tests, PM timer synthetic FADT tests, runtime-contract checkers, and Clang Static Analyzer (18 translation units).
- All shell scripts pass `bash -n`.
- Two consecutive default clean builds with local Swift Clang 17.0.0 / LLD 17.0.0, identical input and `/Brepro` produced identical EFI SHA-256.
- The full release gate passed source/host/static validation and stopped at the first QEMU boot runner with exit code 2 because QEMU is not installed. No QEMU runtime PASS is claimed here.
- CI workflow pins upstream LLVM 17.0.6 and installs QEMU/OVMF. It has not been pushed or triggered from this workspace.
- NVMe writes remain disabled by default. Any persistence tests must use disposable VM disks. LaraFS v1 has no journal/COW or power-loss recovery.
