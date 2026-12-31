#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT_DIR="${1:-$ROOT/release_packages/0_10_6}"
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"
cd "$ROOT"

for tool in git sha256sum clang lld-link python3 zip unzip tar; do
  command -v "$tool" >/dev/null 2>&1 || { echo "ERROR: $tool is required." >&2; exit 2; }
done

if [[ -n "$(git status --porcelain)" ]]; then
  echo 'ERROR: refusing to package a dirty working tree; commit all release changes first.' >&2
  git status --short >&2
  exit 2
fi

COMMIT="$(git rev-parse --verify HEAD)"
PARENT="$(git rev-parse HEAD^)"
BRANCH="$(git branch --show-current)"
CLANG_VERSION="$(clang --version | head -n 1)"
LLD_VERSION="$(lld-link --version | head -n 1)"

PACKAGE_NAME="LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW"
PACKAGE_ROOT="$OUT_DIR/$PACKAGE_NAME"
EVIDENCE_INPUT="$OUT_DIR/evidence"
FINAL_ZIP="$OUT_DIR/${PACKAGE_NAME}.zip"
rm -rf "$PACKAGE_ROOT"
mkdir -p "$PACKAGE_ROOT/01_SOURCE_AND_GIT" \
  "$PACKAGE_ROOT/02_EFI" "$PACKAGE_ROOT/03_TOOLCHAINS" \
  "$PACKAGE_ROOT/04_TEST_EVIDENCE" "$PACKAGE_ROOT/05_REVIEW"

# Clear every build option inherited from the caller. The three invocations below
# then set only the options used by the corresponding official build/runner.
BUILD_FLAG_VARS=(
  LARATIVA_ENABLE_PROCESS_REAPER_STRESS
  LARATIVA_PROCESS_REAPER_ELF_STRESS
  LARATIVA_ELF_LOADER_SMOKE
  LARATIVA_LARAFS_ELF_REBOOT_TEST
  LARATIVA_ELF_LOADER_FIRST
  LARATIVA_CLOCK_VALIDATION_LONG
  LARATIVA_REAPER_STRESS_FAST
  LARATIVA_NVME_FAULT_INJECTION
  LARATIVA_TEST_IOAPIC_FAIL_IRQ1
  LARATIVA_TEST_IOAPIC_FAIL_IRQ12
  LARATIVA_TEST_H2_IRQ_FALLBACK
  LARATIVA_LARAFS_REBOOT_TEST
  LARATIVA_USER_DEMO_VARIANT
)
UNSET_BUILD_FLAGS=()
for name in "${BUILD_FLAG_VARS[@]}"; do UNSET_BUILD_FLAGS+=(-u "$name"); done

write_flags() {
  local variant="$1"
  case "$variant" in
    default)
      cat <<'FLAGS'
LARATIVA_ENABLE_PROCESS_REAPER_STRESS=0
LARATIVA_PROCESS_REAPER_ELF_STRESS=0
LARATIVA_ELF_LOADER_SMOKE=0
LARATIVA_LARAFS_ELF_REBOOT_TEST=0
LARATIVA_ELF_LOADER_FIRST=0
LARATIVA_CLOCK_VALIDATION_LONG=0
LARATIVA_REAPER_STRESS_FAST=0
LARATIVA_NVME_FAULT_INJECTION=empty
LARATIVA_TEST_IOAPIC_FAIL_IRQ1=0
LARATIVA_TEST_IOAPIC_FAIL_IRQ12=0
LARATIVA_TEST_H2_IRQ_FALLBACK=0
LARATIVA_LARAFS_REBOOT_TEST=0
LARATIVA_USER_DEMO_VARIANT=1 (build.sh default)
FLAGS
      ;;
    larafs)
      cat <<'FLAGS'
LARATIVA_ENABLE_PROCESS_REAPER_STRESS=0
LARATIVA_PROCESS_REAPER_ELF_STRESS=0
LARATIVA_ELF_LOADER_SMOKE=1
LARATIVA_LARAFS_ELF_REBOOT_TEST=1
LARATIVA_ELF_LOADER_FIRST=0
LARATIVA_CLOCK_VALIDATION_LONG=0
LARATIVA_REAPER_STRESS_FAST=0
LARATIVA_NVME_FAULT_INJECTION=empty
LARATIVA_TEST_IOAPIC_FAIL_IRQ1=0
LARATIVA_TEST_IOAPIC_FAIL_IRQ12=0
LARATIVA_TEST_H2_IRQ_FALLBACK=0
LARATIVA_LARAFS_REBOOT_TEST=0
LARATIVA_USER_DEMO_VARIANT=1 (build.sh default)
FLAGS
      ;;
    stress)
      cat <<'FLAGS'
LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1
LARATIVA_PROCESS_REAPER_ELF_STRESS=1
LARATIVA_ELF_LOADER_SMOKE=1
LARATIVA_LARAFS_ELF_REBOOT_TEST=0
LARATIVA_ELF_LOADER_FIRST=0
LARATIVA_CLOCK_VALIDATION_LONG=0
LARATIVA_REAPER_STRESS_FAST=1
LARATIVA_NVME_FAULT_INJECTION=empty
LARATIVA_TEST_IOAPIC_FAIL_IRQ1=0
LARATIVA_TEST_IOAPIC_FAIL_IRQ12=0
LARATIVA_TEST_H2_IRQ_FALLBACK=0
LARATIVA_LARAFS_REBOOT_TEST=0
LARATIVA_USER_DEMO_VARIANT=1 (build.sh default)
FLAGS
      ;;
    *) echo "ERROR: unknown build variant: $variant" >&2; return 2 ;;
  esac
}

write_toolchain_manifest() {
  local output="$1" variant="$2" efi_file="$3" efi_hash="$4"
  {
    printf '\npackage-build-variant=%s\n' "$variant"
    printf 'efi_filename=%s\nefi_sha256=%s\n' "$efi_file" "$efi_hash"
    printf 'compiler_name=clang\ncompiler_version=%s\n' "$CLANG_VERSION"
    printf 'linker_name=lld-link\nlinker_version=%s\n' "$LLD_VERSION"
    printf 'build_target=x86_64-pc-win32-coff\n'
    printf 'flags_begin\n'
    write_flags "$variant"
    printf 'flags_end\n'
  } >> "$output"
}

REPRO_LOG="$PACKAGE_ROOT/04_TEST_EVIDENCE/REPRODUCIBILITY.log"
printf 'Same-toolchain rebuild hash comparison\n' > "$REPRO_LOG"
REPRO_STATUS=PASS
build_candidate() {
  local variant="$1" output_efi="$2" toolchain_name="$3" build_log="$4"
  shift 4
  local -a selected_env=("$@")
  local digest rebuild_digest rebuild_log
  echo "=== Building EFI candidate: $variant ==="
  env "${UNSET_BUILD_FLAGS[@]}" "${selected_env[@]}" bash "$ROOT/build.sh" 2>&1 | tee "$build_log"
  [[ -s "$ROOT/build/BOOTX64.EFI" ]] || { echo "ERROR: $variant build did not produce BOOTX64.EFI." >&2; exit 1; }
  cp "$ROOT/build/BOOTX64.EFI" "$output_efi"
  digest="$(sha256sum "$output_efi" | awk '{print $1}')"
  cp "$ROOT/build/TOOLCHAIN.txt" "$PACKAGE_ROOT/03_TOOLCHAINS/$toolchain_name"
  write_toolchain_manifest "$PACKAGE_ROOT/03_TOOLCHAINS/$toolchain_name" "$variant" "$(basename "$output_efi")" "$digest"
  printf '%s  %s\n' "$digest" "$(basename "$output_efi")" >> "$PACKAGE_ROOT/02_EFI/EFI_SHA256SUMS.txt"

  # Re-run the identical build using the same selected environment and compiler.
  rebuild_log="$PACKAGE_ROOT/04_TEST_EVIDENCE/BUILD_REBUILD_${variant^^}.log"
  env "${UNSET_BUILD_FLAGS[@]}" "${selected_env[@]}" bash "$ROOT/build.sh" > "$rebuild_log" 2>&1
  rebuild_digest="$(sha256sum "$ROOT/build/BOOTX64.EFI" | awk '{print $1}')"
  if [[ "$digest" == "$rebuild_digest" ]]; then
    printf 'PASS: %s same-toolchain rebuild hash=%s\n' "$variant" "$digest" | tee -a "$REPRO_LOG"
  else
    REPRO_STATUS=NOT_PROVEN
    printf 'NOT PROVEN: %s original_sha256=%s rebuild_sha256=%s\n' \
      "$variant" "$digest" "$rebuild_digest" | tee -a "$REPRO_LOG"
  fi
}

# All EFI candidates are built here from the exact committed source. The stress
# invocation intentionally matches the official runner's four environment flags.
build_candidate default \
  "$PACKAGE_ROOT/02_EFI/BOOTX64_DEFAULT.EFI" \
  TOOLCHAIN_DEFAULT.txt "$PACKAGE_ROOT/04_TEST_EVIDENCE/BUILD_DEFAULT.log"

build_candidate larafs \
  "$PACKAGE_ROOT/02_EFI/BOOTX64_LARAFS_ELF_VFS.EFI" \
  TOOLCHAIN_LARAFS_ELF_VFS.txt "$PACKAGE_ROOT/04_TEST_EVIDENCE/BUILD_LARAFS_ELF_VFS.log" \
  LARATIVA_ELF_LOADER_SMOKE=1 LARATIVA_LARAFS_ELF_REBOOT_TEST=1

build_candidate stress \
  "$PACKAGE_ROOT/02_EFI/BOOTX64_ELF_REAPER_STRESS.EFI" \
  TOOLCHAIN_ELF_REAPER_STRESS.txt "$PACKAGE_ROOT/04_TEST_EVIDENCE/BUILD_ELF_REAPER_STRESS.log" \
  LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1 \
  LARATIVA_PROCESS_REAPER_ELF_STRESS=1 \
  LARATIVA_ELF_LOADER_SMOKE=1 \
  LARATIVA_REAPER_STRESS_FAST=1

# Preserve generated stress fixture source as build provenance, not as kernel source.
cp "$ROOT/build/elf_reaper_image.c" "$PACKAGE_ROOT/03_TOOLCHAINS/elf_reaper_image.c"
cp "$ROOT/build/elf_reaper_image.h" "$PACKAGE_ROOT/03_TOOLCHAINS/elf_reaper_image.h"

# Restore the ordinary default output after producing all candidate EFI images.
env "${UNSET_BUILD_FLAGS[@]}" bash "$ROOT/build.sh" \
  > "$PACKAGE_ROOT/04_TEST_EVIDENCE/BUILD_DEFAULT_RESTORED.log" 2>&1

if [[ -n "$(git status --porcelain)" ]]; then
  echo 'ERROR: build modified tracked source files; refusing to package an ambiguous tree.' >&2
  git status --short >&2
  exit 1
fi

# Export the exact commit and complete repository history.
SOURCE_ZIP="$PACKAGE_ROOT/01_SOURCE_AND_GIT/LARATIVA_OS_0_10_6_SOURCE.zip"
BUNDLE="$PACKAGE_ROOT/01_SOURCE_AND_GIT/LARATIVA_OS_0_10_6_REPO.bundle"
git archive --format=zip --prefix=LARATIVA_OS_0_10_6/ "$COMMIT" > "$SOURCE_ZIP"
git bundle create "$BUNDLE" --all
git bundle verify "$BUNDLE" >/dev/null
(
  cd "$(dirname "$SOURCE_ZIP")"
  sha256sum "$(basename "$SOURCE_ZIP")" > "$(basename "$SOURCE_ZIP").sha256"
  sha256sum "$(basename "$BUNDLE")" > "$(basename "$BUNDLE").sha256"
)

# Package-supplied validation evidence is copied into one consolidated review tree.
if [[ -d "$EVIDENCE_INPUT" ]]; then
  while IFS= read -r -d '' file; do
    cp "$file" "$PACKAGE_ROOT/04_TEST_EVIDENCE/$(basename "$file")"
  done < <(find "$EVIDENCE_INPUT" -maxdepth 1 -type f -print0 | sort -z)
fi

# Commit identity and a machine-generated patch are part of the review handoff.
cat > "$PACKAGE_ROOT/05_REVIEW/COMMIT_IDENTITY.txt" <<EOF_ID
project=LARATIVA OS
work_scope=Task 3 preparation package correction only; no Task 3 feature implementation
commit=$COMMIT
parent=$PARENT
branch=$BRANCH
working_tree=clean
compiler=$CLANG_VERSION
linker=$LLD_VERSION
EOF_ID

git diff --stat "$PARENT" "$COMMIT" > "$PACKAGE_ROOT/05_REVIEW/DIFF_STAT.txt"
git diff --no-ext-diff --binary "$PARENT" "$COMMIT" > "$PACKAGE_ROOT/05_REVIEW/FULL_COMMIT_PATCH.patch"

cat > "$PACKAGE_ROOT/05_REVIEW/CLAUDE_REVIEW_INSTRUCTIONS.md" <<'EOF_REVIEW'
# Claude review: LARATIVA OS Task 3 preparation package correction

This package is a packaging/test-evidence correction only. It is not Task 3 feature work.

Review the single source commit and verify:
1. `package_release_0_10_6.sh` builds default, LaraFS/VFS and ELF reaper stress EFI candidates itself.
2. The stress build uses the exact four environment flags from `run_elf_reaper_stress_qemu.sh`.
3. Package and toolchain manifests record each EFI SHA-256, all effective build flag values, compiler/linker names and versions.
4. Runtime status is reported exactly as PASS/FAIL/NOT RUN; absence of QEMU/OVMF must not be represented as a runtime pass.
5. `validate.sh` runs M6, M7 and M8 validators, and their assertions reflect the current source symbols.
6. The relocation test runs the actual package script from a moved Git checkout.
7. Analyzer coverage is stated as translation units, not tests or whole-kernel coverage.
8. No kernel behavior/source is changed by this correction commit.

The external outer-ZIP `.sha256` sidecar authenticates the ZIP. The internal SHA-256 manifest covers all files inside the ZIP except itself, avoiding a self-referential digest. Same-toolchain reproducibility is demonstrated only for exact compiler/linker versions recorded in the manifests; cross-version reproducibility is NOT PROVEN.
EOF_REVIEW

# Package manifest includes hashes and complete flag/compiler identity for all three EFI images.
DEFAULT_HASH="$(sha256sum "$PACKAGE_ROOT/02_EFI/BOOTX64_DEFAULT.EFI" | awk '{print $1}')"
LARAFS_HASH="$(sha256sum "$PACKAGE_ROOT/02_EFI/BOOTX64_LARAFS_ELF_VFS.EFI" | awk '{print $1}')"
STRESS_HASH="$(sha256sum "$PACKAGE_ROOT/02_EFI/BOOTX64_ELF_REAPER_STRESS.EFI" | awk '{print $1}')"
SOURCE_HASH="$(sha256sum "$SOURCE_ZIP" | awk '{print $1}')"
BUNDLE_HASH="$(sha256sum "$BUNDLE" | awk '{print $1}')"
{
  printf 'format=LARATIVA_OS_TASK3_PREP_PACKAGE_MANIFEST_v2\n'
  printf 'project=LARATIVA OS\nrelease=0.10.6-task3-prep-review-correction\n'
  printf 'commit=%s\nparent=%s\nbranch=%s\n' "$COMMIT" "$PARENT" "$BRANCH"
  printf 'compiler_name=clang\ncompiler_version=%s\n' "$CLANG_VERSION"
  printf 'linker_name=lld-link\nlinker_version=%s\n' "$LLD_VERSION"
  printf 'target=x86_64-pc-win32-coff\n'
  printf 'same_toolchain_rebuild=%s\n' "$REPRO_STATUS"
  printf 'cross_compiler_version_reproducibility=NOT_PROVEN\n'
  printf 'source_zip=%s\nsource_zip_sha256=%s\n' "$(basename "$SOURCE_ZIP")" "$SOURCE_HASH"
  printf 'git_bundle=%s\ngit_bundle_sha256=%s\n' "$(basename "$BUNDLE")" "$BUNDLE_HASH"
  printf 'efi_default=BOOTX64_DEFAULT.EFI\nefi_default_sha256=%s\n' "$DEFAULT_HASH"
  printf 'efi_larafs_elf_vfs=BOOTX64_LARAFS_ELF_VFS.EFI\nefi_larafs_elf_vfs_sha256=%s\n' "$LARAFS_HASH"
  printf 'efi_elf_reaper_stress=BOOTX64_ELF_REAPER_STRESS.EFI\nefi_elf_reaper_stress_sha256=%s\n' "$STRESS_HASH"
  printf '\n[flags.default]\n'; write_flags default
  printf '\n[flags.larafs_elf_vfs]\n'; write_flags larafs
  printf '\n[flags.elf_reaper_stress]\n'; write_flags stress
  printf '\n[toolchains]\n'
  printf 'toolchain_default=TOOLCHAIN_DEFAULT.txt\n'
  printf 'toolchain_larafs_elf_vfs=TOOLCHAIN_LARAFS_ELF_VFS.txt\n'
  printf 'toolchain_elf_reaper_stress=TOOLCHAIN_ELF_REAPER_STRESS.txt\n'
  printf '\nouter_zip_sha256=recorded in adjacent .sha256 sidecar (not self-embedded)\n'
} > "$PACKAGE_ROOT/01_SOURCE_AND_GIT/LARATIVA_OS_0_10_6_PACKAGE_MANIFEST.txt"

# Every file in the review tree, including all EFI and toolchain manifests, gets
# an internal SHA-256 entry. The manifest itself is intentionally excluded.
(
  cd "$PACKAGE_ROOT"
  find . -type f ! -name PACKAGE_SHA256_MANIFEST.txt -print0 \
    | sort -z | xargs -0 sha256sum > PACKAGE_SHA256_MANIFEST.txt
)

# Create the single consolidated outer review ZIP and its adjacent SHA-256.
rm -f "$FINAL_ZIP" "$FINAL_ZIP.sha256"
(
  cd "$OUT_DIR"
  zip -q -r "$FINAL_ZIP" "$PACKAGE_NAME"
)
unzip -t "$FINAL_ZIP" >/dev/null
bash "$ROOT/tools/write_zip_sha256.sh" "$FINAL_ZIP" >/dev/null

# Verify that the stress candidate and its manifest are truly inside the ZIP.
unzip -l "$FINAL_ZIP" | grep -Fq "$PACKAGE_NAME/02_EFI/BOOTX64_ELF_REAPER_STRESS.EFI"
unzip -p "$FINAL_ZIP" "$PACKAGE_NAME/01_SOURCE_AND_GIT/LARATIVA_OS_0_10_6_PACKAGE_MANIFEST.txt" \
  | grep -Fq "efi_elf_reaper_stress_sha256=$STRESS_HASH"

printf 'PASS: packaged exact clean commit %s (parent %s)\n' "$COMMIT" "$PARENT"
printf 'EFI DEFAULT: %s\n' "$DEFAULT_HASH"
printf 'EFI LARAFS/VFS: %s\n' "$LARAFS_HASH"
printf 'EFI ELF REAPER STRESS: %s\n' "$STRESS_HASH"
printf 'FINAL ZIP: %s\n' "$FINAL_ZIP"
printf 'FINAL ZIP SHA256: %s\n' "$(awk '{print $1}' "$FINAL_ZIP.sha256")"
printf 'INTERNAL MANIFEST: %s\n' "$PACKAGE_ROOT/PACKAGE_SHA256_MANIFEST.txt"
