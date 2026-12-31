#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT_DIR="${1:-$ROOT/release_packages/0_10_6}"
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"
cd "$ROOT"
if [[ -n "$(git status --porcelain)" ]]; then
  echo 'ERROR: refusing to package a dirty working tree; commit all release changes first.' >&2
  exit 2
fi
COMMIT="$(git rev-parse HEAD)"
SOURCE_ZIP="$OUT_DIR/LARATIVA_OS_0_10_6_SOURCE.zip"
BUNDLE="$OUT_DIR/LARATIVA_OS_0_10_6_REPO.bundle"
git archive --format=zip --prefix=LARATIVA_OS_0_10_6/ HEAD > "$SOURCE_ZIP"
git bundle create "$BUNDLE" --all
# Apply a sidecar to every ZIP package already present in the export directory,
# not just the source archive generated above.
mapfile -d '' ZIP_PACKAGES < <(find "$OUT_DIR" -maxdepth 1 -type f -iname '*.zip' -print0 | sort -z)
if [[ "${#ZIP_PACKAGES[@]}" -eq 0 ]]; then
  echo 'ERROR: no ZIP packages were produced.' >&2
  exit 1
fi
bash "$ROOT/tools/write_zip_sha256.sh" "${ZIP_PACKAGES[@]}"
{
  printf 'commit=%s\n' "$COMMIT"
  printf 'repo_bundle=%s\n' "$(basename "$BUNDLE")"
  for archive in "${ZIP_PACKAGES[@]}"; do
    printf 'zip=%s\nsha256=%s\nsidecar=%s\n' \
      "$(basename "$archive")" \
      "$(awk '{print $1}' "$archive.sha256")" \
      "$(basename "$archive.sha256")"
  done
} > "$OUT_DIR/LARATIVA_OS_0_10_6_PACKAGE_MANIFEST.txt"
echo "PASS: packaged exact clean commit $COMMIT"
echo "SOURCE: $SOURCE_ZIP"
echo "CHECKSUM: $SOURCE_ZIP.sha256"
echo "BUNDLE: $BUNDLE"
echo "ZIP packages checksummed: ${#ZIP_PACKAGES[@]}"
