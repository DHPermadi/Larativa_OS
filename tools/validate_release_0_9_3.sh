#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
echo '[0.9.3] Run clean build, host tests, static validators and Clang analyzer.'
bash tools/validate_release_m9_m14.sh
echo 'PASS: LARATIVA OS 0.9.3 full release gate (source + host + QEMU/OVMF acceptance) completed.'
