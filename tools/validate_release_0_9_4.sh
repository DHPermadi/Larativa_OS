#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
echo '[0.9.4] Running clean build, host tests, static validation and Clang analyzer.'
clang --version | head -1
lld-link --version | head -1
bash tools/validate_release_m9_m14.sh
echo 'PASS: LARATIVA OS 0.9.4 full release gate completed, including all QEMU/OVMF runtime suites.'
