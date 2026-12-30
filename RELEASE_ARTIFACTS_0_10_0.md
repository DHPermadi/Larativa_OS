# LARATIVA OS 0.10.0 — Artifact Guide

- `LARATIVA_OS_0_10_0_BOOTX64_DEFAULT.EFI`: default EFI, excludes the ELF smoke fixture.
- `LARATIVA_OS_0_10_0_BOOTX64_ELF_SMOKE.EFI`: special EFI built with `LARATIVA_ELF_LOADER_SMOKE=1`; intended only for QEMU+OVMF runtime acceptance.
- `TOOLCHAIN_DEFAULT_LOCAL.txt` and `TOOLCHAIN_ELF_SMOKE_LOCAL.txt`: local Swift Clang/LLD 17.0.0 manifests for both images.
- `SHA256SUMS_0_10_0.txt`: hashes for both EFI files, source ZIP and Git bundle.
- `RELEASE_STATUS_0_10_0.md`: what passed locally and what remains untested.
- `CLAUDE_REVIEW_BRIEF_0_10_0.md`: exact audit targets and runtime checklist.
- `LARATIVA_OS_0_10_0_SOURCE_REPO.bundle`: Git repository with commit history.

QEMU/OVMF is unavailable in the local workspace. Do not describe the smoke EFI as runtime-passed until a serial log from the exact SHA-256 artifact is attached.
