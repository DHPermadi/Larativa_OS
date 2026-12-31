#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SCRIPT="$ROOT/tools/package_release_0_10_6.sh"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

mkdir -p "$TMP/original/export"
printf 'portable git bundle checksum fixture\n' > "$TMP/original/export/LARATIVA_OS_TEST.bundle"
(
  cd "$TMP/original/export"
  sha256sum LARATIVA_OS_TEST.bundle > LARATIVA_OS_TEST.bundle.sha256
)

# Move the delivery folder to prove the sidecar contains no absolute path.
mv "$TMP/original/export" "$TMP/relocated-export"
(
  cd "$TMP/relocated-export"
  sha256sum -c LARATIVA_OS_TEST.bundle.sha256
)

if grep -F "$TMP/original/export" "$TMP/relocated-export/LARATIVA_OS_TEST.bundle.sha256" >/dev/null; then
  echo 'FAIL: bundle checksum sidecar contains an absolute source path' >&2
  exit 1
fi
if ! grep -Fq '(cd "$OUT_DIR" && sha256sum "$(basename "$BUNDLE")" > "$(basename "$BUNDLE").sha256")' "$SCRIPT"; then
  echo 'FAIL: release packager does not create bundle checksum from the export directory' >&2
  exit 1
fi

echo 'PASS: Git bundle checksum sidecar verifies after its delivery folder is relocated'
