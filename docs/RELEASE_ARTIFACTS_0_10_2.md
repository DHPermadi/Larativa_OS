# LARATIVA OS 0.10.2 — Release Artifacts

- Source revision: `main`, release patch commit recorded in the review pack.
- Default EFI: `BOOTX64_DEFAULT.EFI`.
- First-user-process EFI: `BOOTX64_FIRST_ELF.EFI`.
- Multi-page ELF reaper stress EFI: `BOOTX64_ELF_REAPER_STRESS.EFI`.
- Exact hashes and toolchain identities are in `release_evidence/0_10_2/` and the external package `SHA256SUMS_0_10_2.txt`.
- QEMU stress runner supports `ELF_REAPER_EFI=/absolute/path/...` to boot the supplied stress candidate without rebuilding it.

The source ZIP excludes `.git` and transient `build/` outputs. The Git bundle contains full commit history. Runtime logs in the package record the QEMU-not-installed blocker and do not imply runtime PASS.
