#!/usr/bin/env python3
"""Source-contract checks for exact-EFI and two-boot disk hash acceptance."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
runner = (ROOT / "tools/run_larafs_elf_reboot_qemu.sh").read_text(encoding="utf-8")
verifier = (ROOT / "tools/verify_larafs_elf_disk.py").read_text(encoding="utf-8")
checksum = (ROOT / "tools/write_zip_sha256.sh").read_text(encoding="utf-8")
package = (ROOT / "tools/package_release_0_10_6.sh").read_text(encoding="utf-8")
test = (ROOT / "tests/test_larafs_elf_disk_verifier.py").read_text(encoding="utf-8")

checks = {
    "two-boot runner accepts only its dedicated LARAFS_ELF_REBOOT_EFI variable":
        'SUPPLIED_EFI="${LARAFS_ELF_REBOOT_EFI:-}"' in runner
        and "ELF_REAPER_EFI" not in runner
        and 'SUPPLIED_EFI_VARIABLE="LARAFS_ELF_REBOOT_EFI"' in runner
        and "Using supplied LaraFS ELF reboot EFI candidate:" in runner,
    "supplied-EFI path generates binary-only fixture in build output and skips build.sh":
        'if [[ -n "$SUPPLIED_EFI" ]]; then' in runner
        and 'python3 "$ROOT/tools/generate_elf_smoke_image.py" --binary-output "$FIXTURE"' in runner
        and 'args.c_output is not None' in (ROOT / "tools/generate_elf_smoke_image.py").read_text(encoding="utf-8")
        and runner.index('if [[ -n "$SUPPLIED_EFI" ]]; then') < runner.index('LARATIVA_ELF_LOADER_SMOKE=1 LARATIVA_LARAFS_ELF_REBOOT_TEST=1 bash "$ROOT/build.sh"'),
    "runner refuses missing or invalid Git source identity and dirty trees":
        'git -C "$ROOT" rev-parse --verify HEAD' in runner
        and 'git -C "$ROOT" status --porcelain' in runner
        and 'source_commit=$SOURCE_COMMIT' in runner,
    "runner records the supplied EFI SHA-256": "efi_sha256=$EFI_SHA256" in runner,
    "runner snapshots the same disk before boot 1, between boots and after boot 2 and prints all three hashes":
        all(token in runner for token in ("disk.before-boot1.img", "disk.after-boot1-before-boot2.img", "disk.after-boot2.img",
                                         "echo \"disk_sha256_before_boot1=", "echo \"disk_sha256_after_boot1_before_boot2=",
                                         "echo \"disk_sha256_after_boot2=")),
    "disk verifier confirms zero fixture area before boot 1 and exact fixture after boot 1":
        "before[start:end] != bytes(file_size)" in verifier and "after_first[start:end] != fixture" in verifier,
    "disk verifier rejects writes outside fixture extent": "outside the ELF fixture extent" in verifier,
    "disk verifier requires identical post-boot-1 and post-boot-2 bytes/hashes":
        "after_second != after_first" in verifier and "disk_sha256_after_boot1_before_boot2" in verifier,
    "ZIP checksum helper writes an adjacent .sha256 sidecar using SHA-256":
        'sidecar="${archive}.sha256"' in checksum and "sha256sum" in checksum,
    "release packager builds all three EFI candidates and emits one checksummed review ZIP with an internal manifest":
        all(token in package for token in ("build_candidate default", "build_candidate larafs", "build_candidate stress",
                                           "BOOTX64_ELF_REAPER_STRESS.EFI", "FINAL_ZIP", "PACKAGE_SHA256_MANIFEST.txt",
                                           "tools/write_zip_sha256.sh", "efi_elf_reaper_stress_sha256=")),
    "ZIP checksum regression is included in the complete host suite":
        'tests/test_write_zip_sha256.sh' in (ROOT / "tests/run_host_tests.sh").read_text(encoding="utf-8"),
    "host regression covers tampered disk data and post-boot-2 modification":
        "outside-extent mutation was accepted" in test and "post-boot-2 disk mutation was accepted" in test,
    "both platform builds generate optional smoke C source only below build/":
        '--c-output "$BUILD/elf_smoke_image.c"' in (ROOT / "build.sh").read_text(encoding="utf-8")
        and "--c-output (Join-Path $Build 'elf_smoke_image.c')" in (ROOT / "build.ps1").read_text(encoding="utf-8")
        and 'build\\elf_smoke_image.c' in (ROOT / "build.ps1").read_text(encoding="utf-8"),
    "release package contains source ZIP, Git bundle, all three EFI candidates and package/toolchain manifests":
        all(token in package for token in ("BOOTX64_DEFAULT.EFI", "BOOTX64_LARAFS_ELF_VFS.EFI",
                                             "BOOTX64_ELF_REAPER_STRESS.EFI", "EFI_SHA256SUMS.txt",
                                             "LARATIVA_OS_0_10_6_PACKAGE_MANIFEST.txt", "TOOLCHAIN_ELF_REAPER_STRESS.txt",
                                             "compiler_version=", "LARATIVA_ELF_LOADER_SMOKE=1",
                                             "LARATIVA_REAPER_STRESS_FAST=1", "git bundle create")),
    "host suite exercises missing-Git and dirty-tree source identity failures":
        'tests/test_larafs_runner_source_identity.sh' in (ROOT / "tests/run_host_tests.sh").read_text(encoding="utf-8"),
}
for label, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + label)
if not all(checks.values()):
    raise SystemExit(1)
print(f"PASS: {len(checks)} exact-EFI, disk-integrity and ZIP-checksum contracts")
