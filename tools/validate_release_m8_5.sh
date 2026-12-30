#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

echo "[GATE] Building clean M8.5 EFI image"
bash build.sh
echo "[GATE] Running M2-M8.5 static and host validation"
bash tools/validate.sh
echo "[GATE] Running exact-build QEMU + OVMF scheduler/IPC regression"
bash tools/run_m8_4_qemu.sh
echo "PASS: M8.5 build/polish and M8.4 scheduler/IPC runtime regression completed."
