#!/usr/bin/env bash
set -euo pipefail
if [[ "$#" -lt 1 ]]; then
  echo "Usage: $0 archive.zip [archive2.zip ...]" >&2
  exit 2
fi
command -v sha256sum >/dev/null 2>&1 || { echo 'ERROR: sha256sum is required.' >&2; exit 2; }
for archive in "$@"; do
  [[ -f "$archive" && ! -L "$archive" ]] || { echo "ERROR: ZIP must be an existing regular non-symlink file: $archive" >&2; exit 2; }
  case "${archive,,}" in *.zip) ;; *) echo "ERROR: expected a .zip archive: $archive" >&2; exit 2 ;; esac
  if command -v unzip >/dev/null 2>&1; then
    unzip -t "$archive" >/dev/null || { echo "ERROR: ZIP integrity check failed: $archive" >&2; exit 1; }
  fi
  digest="$(sha256sum -- "$archive" | awk '{print $1}')"
  sidecar="${archive}.sha256"
  tmp="${sidecar}.tmp.$$"
  printf '%s  %s\n' "$digest" "$(basename "$archive")" > "$tmp"
  mv -f -- "$tmp" "$sidecar"
  echo "Wrote $sidecar ($digest)"
done
