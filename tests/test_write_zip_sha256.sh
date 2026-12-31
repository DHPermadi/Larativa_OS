#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
python3 - "$TMP/test archive.zip" "$TMP/SECOND_PACKAGE.ZIP" <<'PY'
import sys, zipfile
for path, member in zip(sys.argv[1:], ("hello.txt", "second.txt")):
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr(member, "LARATIVA checksum test\n")
PY
bash "$ROOT/tools/write_zip_sha256.sh" "$TMP/test archive.zip" "$TMP/SECOND_PACKAGE.ZIP"
[[ -s "$TMP/test archive.zip.sha256" && -s "$TMP/SECOND_PACKAGE.ZIP.sha256" ]]
(cd "$TMP" && sha256sum -c 'test archive.zip.sha256' 'SECOND_PACKAGE.ZIP.sha256')
if bash "$ROOT/tools/write_zip_sha256.sh" "$TMP/not-a-zip.txt" >/dev/null 2>&1; then
  echo 'FAIL: checksum helper accepted a non-ZIP path.' >&2
  exit 1
fi
echo 'PASS: ZIP sidecar SHA-256 generation and verification; non-ZIP rejection.'
