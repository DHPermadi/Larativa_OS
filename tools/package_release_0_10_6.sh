#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT_DIR="${1:-$ROOT/release_packages/0_10_6}"
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"
cd "$ROOT"

command -v git >/dev/null 2>&1 || { echo 'ERROR: git is required.' >&2; exit 2; }
command -v sha256sum >/dev/null 2>&1 || { echo 'ERROR: sha256sum is required.' >&2; exit 2; }

if [[ -n "$(git status --porcelain)" ]]; then
  echo 'ERROR: refusing to package a dirty working tree; commit all release changes first.' >&2
  exit 2
fi
COMMIT="$(git rev-parse --verify HEAD)"
PARENT="$(git rev-parse HEAD^)"

SOURCE_ZIP="$OUT_DIR/LARATIVA_OS_0_10_6_SOURCE.zip"
BUNDLE="$OUT_DIR/LARATIVA_OS_0_10_6_REPO.bundle"
EFI_DEFAULT="$OUT_DIR/BOOTX64_DEFAULT.EFI"
EFI_LARAFS="$OUT_DIR/BOOTX64_LARAFS_ELF_VFS.EFI"

# Build both deliverable EFI candidates from this exact committed source.
bash "$ROOT/build.sh"
[[ -s "$ROOT/build/BOOTX64.EFI" ]] || { echo 'ERROR: default EFI build did not produce an artifact.' >&2; exit 1; }
cp "$ROOT/build/BOOTX64.EFI" "$EFI_DEFAULT"
cp "$ROOT/build/TOOLCHAIN.txt" "$OUT_DIR/TOOLCHAIN_DEFAULT.txt"

LARATIVA_ELF_LOADER_SMOKE=1 LARATIVA_LARAFS_ELF_REBOOT_TEST=1 bash "$ROOT/build.sh"
[[ -s "$ROOT/build/BOOTX64.EFI" && -s "$ROOT/build/ELF_SMOKE_IMAGE.ELF" ]] || {
  echo 'ERROR: LaraFS/VFS ELF EFI build did not produce required artifacts.' >&2
  exit 1
}
cp "$ROOT/build/BOOTX64.EFI" "$EFI_LARAFS"
cp "$ROOT/build/TOOLCHAIN.txt" "$OUT_DIR/TOOLCHAIN_LARAFS_ELF_VFS.txt"

# Restore the normal default build and USB copy after producing the special candidate.
bash "$ROOT/build.sh"
if [[ -n "$(git status --porcelain)" ]]; then
  echo 'ERROR: build modified tracked source files; refusing to package an ambiguous tree.' >&2
  git status --short >&2
  exit 1
fi

# Export source and full Git history only after confirming the source tree is still clean.
git archive --format=zip --prefix=LARATIVA_OS_0_10_6/ HEAD > "$SOURCE_ZIP"
git bundle create "$BUNDLE" --all
git bundle verify "$BUNDLE" >/dev/null

# Every ZIP in the export directory gets a matching adjacent SHA-256 sidecar.
mapfile -d '' ZIP_PACKAGES < <(find "$OUT_DIR" -maxdepth 1 -type f -iname '*.zip' -print0 | sort -z)
if [[ "${#ZIP_PACKAGES[@]}" -eq 0 ]]; then
  echo 'ERROR: no ZIP packages were produced.' >&2
  exit 1
fi
bash "$ROOT/tools/write_zip_sha256.sh" "${ZIP_PACKAGES[@]}"

(cd "$OUT_DIR" && sha256sum BOOTX64_DEFAULT.EFI BOOTX64_LARAFS_ELF_VFS.EFI > EFI_SHA256SUMS.txt)
(cd "$OUT_DIR" && sha256sum "$(basename "$BUNDLE")" > "$(basename "$BUNDLE").sha256")
DEFAULT_SHA="$(sha256sum "$EFI_DEFAULT" | awk '{print $1}')"
LARAFS_SHA="$(sha256sum "$EFI_LARAFS" | awk '{print $1}')"
BUNDLE_SHA="$(sha256sum "$BUNDLE" | awk '{print $1}')"
{
  printf 'release=0.10.6-review-correction\n'
  printf 'commit=%s\nparent=%s\n' "$COMMIT" "$PARENT"
  printf 'source_zip=%s\nsource_zip_sha256=%s\nsource_zip_sidecar=%s.sha256\n' \
    "$(basename "$SOURCE_ZIP")" "$(awk '{print $1}' "$SOURCE_ZIP.sha256")" "$(basename "$SOURCE_ZIP")"
  printf 'git_bundle=%s\ngit_bundle_sha256=%s\ngit_bundle_sidecar=%s.sha256\n' \
    "$(basename "$BUNDLE")" "$BUNDLE_SHA" "$(basename "$BUNDLE")"
  printf 'efi_default=%s\nefi_default_sha256=%s\n' "$(basename "$EFI_DEFAULT")" "$DEFAULT_SHA"
  printf 'efi_larafs_elf_vfs=%s\nefi_larafs_elf_vfs_sha256=%s\n' "$(basename "$EFI_LARAFS")" "$LARAFS_SHA"
  printf 'efi_manifest=%s\n' 'EFI_SHA256SUMS.txt'
  printf 'toolchain_default=%s\ntoolchain_larafs_elf_vfs=%s\n' 'TOOLCHAIN_DEFAULT.txt' 'TOOLCHAIN_LARAFS_ELF_VFS.txt'
  for archive in "${ZIP_PACKAGES[@]}"; do
    printf 'zip=%s\nzip_sha256=%s\nzip_sidecar=%s\n' \
      "$(basename "$archive")" \
      "$(awk '{print $1}' "$archive.sha256")" \
      "$(basename "$archive.sha256")"
  done
} > "$OUT_DIR/LARATIVA_OS_0_10_6_PACKAGE_MANIFEST.txt"

echo "PASS: packaged exact clean commit $COMMIT (parent $PARENT)"
echo "SOURCE: $SOURCE_ZIP"
echo "CHECKSUM: $SOURCE_ZIP.sha256"
echo "BUNDLE: $BUNDLE"
echo "BUNDLE CHECKSUM: $BUNDLE.sha256"
echo "EFI DEFAULT: $EFI_DEFAULT ($DEFAULT_SHA)"
echo "EFI LARAFS/VFS: $EFI_LARAFS ($LARAFS_SHA)"
echo "MANIFEST: $OUT_DIR/LARATIVA_OS_0_10_6_PACKAGE_MANIFEST.txt"
echo "ZIP packages checksummed: ${#ZIP_PACKAGES[@]}"
