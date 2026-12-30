# LARATIVA OS Prototype 0.10.0 Release Status

## Source/host/static

- Static PIC ELF64 parser and process loading path added.
- Malformed ELF host tests include header/program-header bounds, wrong type/machine, overflow, load-bias alignment, page overlap, W+X, bad entry, dynamic/interpreter and relocation metadata.
- Generated multi-page ELF smoke fixture passes host parser tests.
- Default EFI build excludes the fixture; `LARATIVA_ELF_LOADER_SMOKE=1` opts into a special QEMU image.
- Clock validation now uses a one-second normal boot window and a 15-second dedicated QEMU test window; both have bounded wait/watchdog paths.

## Runtime gates

The release orchestrator is `tools/validate_release_0_10.sh`. It runs long clock accuracy, baseline boot, three ring-3 variants, process reaper stress, H1 timeout/bad-CID fault injection, H2 input IRQ fallback, LaraFS two-boot persistence, and ELF64 loader smoke. `.github/workflows/larativa-0-10-runtime.yml` pins upstream Clang/LLD 17.0.6, installs QEMU/OVMF, checks the exact compiler/linker version strings, and invokes the same release script.

QEMU/OVMF are not installed in the current workspace, so the runtime orchestrator was not run to completion here. GitHub workflow has not been pushed or triggered. Do not mark runtime accepted until exact commit/EFI SHA, OVMF/QEMU versions, and serial logs are archived.

NVMe write remains disabled by default. Do not use host or production disks for persistence tests.
