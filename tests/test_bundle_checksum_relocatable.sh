#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

command -v git >/dev/null
command -v sha256sum >/dev/null
command -v unzip >/dev/null

if [[ -n "$(git -C "$ROOT" status --porcelain)" ]]; then
  echo 'FAIL: relocation integration test requires the committed clean source tree.' >&2
  git -C "$ROOT" status --short >&2
  exit 2
fi

mkdir -p "$TMP/original"
git clone --quiet --no-hardlinks "$ROOT" "$TMP/original/project"
ORIGINAL_PROJECT="$TMP/original/project"
RELOCATED_PARENT="$TMP/relocated"
mkdir -p "$RELOCATED_PARENT"
mv "$ORIGINAL_PROJECT" "$RELOCATED_PARENT/project"
RELOCATED_PROJECT="$RELOCATED_PARENT/project"
EXPORT_DIR="$RELOCATED_PARENT/export"
mkdir -p "$EXPORT_DIR/evidence"
printf 'relocation test evidence\n' > "$EXPORT_DIR/evidence/RELOCATION_SENTINEL.txt"

# Run the actual packager from the moved checkout. This rebuilds all EFI candidates,
# exports its Git bundle/source ZIP, writes manifests and creates the review ZIP.
set +e
bash "$RELOCATED_PROJECT/tools/package_release_0_10_6.sh" "$EXPORT_DIR" \
  > "$RELOCATED_PARENT/PACKAGER_RELOCATION_RUN.log" 2>&1
status=$?
set -e
if [[ "$status" -ne 0 ]]; then
  echo "FAIL: relocated release packager failed with exit status $status; captured output follows:" >&2
  cat "$RELOCATED_PARENT/PACKAGER_RELOCATION_RUN.log" >&2
  exit 1
fi

ZIP="$EXPORT_DIR/LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW.zip"
[[ -s "$ZIP" && -s "$ZIP.sha256" ]]
(
  cd "$EXPORT_DIR"
  sha256sum -c "$(basename "$ZIP").sha256"
)
unzip -t "$ZIP" >/dev/null
unzip -l "$ZIP" | grep -Fq 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/02_EFI/BOOTX64_ELF_REAPER_STRESS.EFI'
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/04_TEST_EVIDENCE/RELOCATION_SENTINEL.txt' \
  | grep -Fq 'relocation test evidence'
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/01_SOURCE_AND_GIT/LARATIVA_OS_0_10_6_PACKAGE_MANIFEST.txt' \
  | grep -Fq 'efi_elf_reaper_stress_sha256='
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/03_TOOLCHAINS/TOOLCHAIN_ELF_REAPER_STRESS.txt' \
  | grep -Fq 'LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1'
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/03_TOOLCHAINS/TOOLCHAIN_ELF_REAPER_STRESS.txt' \
  | grep -Fq 'LARATIVA_PROCESS_REAPER_ELF_STRESS=1'
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/03_TOOLCHAINS/TOOLCHAIN_ELF_REAPER_STRESS.txt' \
  | grep -Fq 'LARATIVA_ELF_LOADER_SMOKE=1'
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/03_TOOLCHAINS/TOOLCHAIN_ELF_REAPER_STRESS.txt' \
  | grep -Fq 'LARATIVA_REAPER_STRESS_FAST=1'
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/03_TOOLCHAINS/TOOLCHAIN_ELF_REAPER_STRESS.txt' \
  | grep -Fq 'compiler_name=clang'
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/03_TOOLCHAINS/TOOLCHAIN_ELF_REAPER_STRESS.txt' \
  | grep -Fq 'compiler_version=clang version '
unzip -p "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/04_TEST_EVIDENCE/REPRODUCIBILITY.log' \
  | grep -Fq 'PASS: stress same-toolchain rebuild hash='

mkdir -p "$TMP/extracted"
unzip -q "$ZIP" 'LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/01_SOURCE_AND_GIT/LARATIVA_OS_0_10_6_REPO.bundle' -d "$TMP/extracted"
git clone --quiet \
  "$TMP/extracted/LARATIVA_OS_TASK3_PREP_CLAUDE_REVIEW/01_SOURCE_AND_GIT/LARATIVA_OS_0_10_6_REPO.bundle" \
  "$TMP/bundle-clone"
EXPECTED_HEAD="$(git -C "$RELOCATED_PROJECT" rev-parse HEAD)"
ACTUAL_HEAD="$(git -C "$TMP/bundle-clone" rev-parse HEAD)"
[[ "$ACTUAL_HEAD" == "$EXPECTED_HEAD" ]]

if grep -R -F "$TMP/original/project" "$EXPORT_DIR" >/dev/null 2>&1; then
  echo 'FAIL: generated package contains its pre-relocation absolute path.' >&2
  exit 1
fi

echo "PASS: real package_release_0_10_6.sh completed from relocated checkout; bundle HEAD=$ACTUAL_HEAD"
