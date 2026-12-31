# LARATIVA OS 0.10.6 — Exact EFI Replay and Package Checksums

## Scope

This maintenance release contains only the three follow-ups to Task 2. It does not start Task 3 and does not modify kernel C/ASM implementation files.

## 1. Run the LaraFS two-boot gate with the exact packaged EFI

Preferred invocation:

```bash
LARAFS_ELF_REBOOT_EFI=/path/to/BOOTX64_LARAFS_ELF_VFS.EFI \
  bash tools/run_larafs_elf_reboot_qemu.sh
```

Only `LARAFS_ELF_REBOOT_EFI` is recognized by this LaraFS gate. `ELF_REAPER_EFI` belongs to the separate process-reaper stress gate and is deliberately ignored here, so a stale environment variable cannot redirect this test. If the dedicated variable is set, the runner validates and copies that exact non-empty EFI file into the boot volume. It generates the binary disk fixture under `build/` only (without emitting or modifying a C source file), but it does not invoke `build.sh` and does not rebuild or replace the supplied EFI. The runner records the supplied EFI SHA-256 and the selected variable name in `RUN_IDENTITY.txt`.

Without the dedicated variable, the prior source-build behavior remains unchanged. The runner now requires a valid Git `HEAD` and a clean working tree before booting; missing Git metadata or a dirty tree fails closed, and `RUN_IDENTITY.txt` records the verified full commit rather than an empty value.

## 2. Record and compare the three disk hashes

The runner captures the same disposable NVMe image at three boundaries:

- before boot 1;
- after boot 1 and before boot 2;
- after boot 2.

Each SHA-256 is printed in runner output and recorded in `DISK_PERSISTENCE_HASHES.txt` plus individual `SHA256SUMS_*.txt` files. The verifier requires the initial ELF file extent to be zero-filled, boot 1 to persist the exact generated fixture without modifying bytes outside that extent, and boot 2 to leave the complete disk byte-identical to the post-boot-1 snapshot. Consequently, the second and third hashes must match, while the first must differ after the fixture write.

## 3. ZIP package checksums

`tools/write_zip_sha256.sh` accepts one or more `.zip` paths and writes an adjacent `<archive>.zip.sha256` GNU SHA-256 sidecar for each archive. When `unzip` is installed, it also runs `unzip -t` before writing the sidecar. Verify a sidecar from its containing directory with:

```bash
sha256sum -c LARATIVA_OS_0_10_6_SOURCE.zip.sha256
```

`tools/package_release_0_10_6.sh [export-directory]` creates a source ZIP and Git bundle, then generates sidecars for every ZIP already present in that export directory. The Git bundle is not a ZIP and therefore does not receive a `.sha256` sidecar from the ZIP helper.

## Validation performed in this workspace

The release acceptance record lists actual results for EFI builds, host tests, source/static checks, Clang Static Analyzer and QEMU availability. A QEMU result is not inferred from source checks or compilation. The user previously relayed an independent Claude PASS for the 0.10.5 two-boot gate using packaged EFI SHA-256 `246cdf3dfc79a88498e62d7657ef127407dce74e845720dd6c197d658b199196`; that result remains external evidence and is not a runtime test of the 0.10.6 maintenance commit.

## Safety and limitations

- Use only the generated disposable virtual disk for persistence tests.
- LaraFS v1 has no journal/COW or power-loss recovery; a clean two-boot result is not a crash-consistency guarantee.
- Hardware NVMe and physical-hardware execution are not covered by this maintenance release.
- Task 3 remains unstarted.


## Reviewer follow-up hardening

- The LaraFS runner no longer reads `ELF_REAPER_EFI`; only `LARAFS_ELF_REBOOT_EFI` can supply an exact candidate.
- Source identity is checked before VM startup. A non-Git source ZIP or dirty checkout is rejected rather than producing a PASS with an empty/ambiguous commit.
- The smoke fixture generator emits only the binary by default. Build scripts explicitly place optional generated C under `build/`; exact-EFI mode emits no C source.
- The release package script now builds and includes both default and LaraFS/VFS EFI 0.10.6 candidates, their SHA-256 manifest, the source ZIP and sidecar, a full-history Git bundle and its checksum, plus `LARATIVA_OS_0_10_6_PACKAGE_MANIFEST.txt`.
