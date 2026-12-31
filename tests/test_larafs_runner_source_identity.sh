#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

make_tree() {
  local dir="$1"
  mkdir -p "$dir/tools"
  cp "$ROOT/tools/run_larafs_elf_reboot_qemu.sh" "$dir/tools/"
}

# A source ZIP/extracted folder without Git metadata must fail before QEMU lookup.
NO_GIT="$TMP/no-git"
make_tree "$NO_GIT"
set +e
NO_GIT_OUT="$(QEMU=missing-qemu-for-test bash "$NO_GIT/tools/run_larafs_elf_reboot_qemu.sh" 2>&1)"
NO_GIT_STATUS=$?
set -e
[[ "$NO_GIT_STATUS" -eq 2 ]]
grep -Fq 'cannot identify source commit' <<<"$NO_GIT_OUT"

# A valid commit with an edited working tree must also fail closed.
DIRTY="$TMP/dirty"
make_tree "$DIRTY"
git -C "$DIRTY" init -q
git -C "$DIRTY" config user.email test@example.invalid
git -C "$DIRTY" config user.name 'LARATIVA test'
printf 'tracked\n' > "$DIRTY/tracked.txt"
git -C "$DIRTY" add .
git -C "$DIRTY" commit -qm 'test fixture'
printf 'dirty\n' >> "$DIRTY/tracked.txt"
set +e
DIRTY_OUT="$(QEMU=missing-qemu-for-test bash "$DIRTY/tools/run_larafs_elf_reboot_qemu.sh" 2>&1)"
DIRTY_STATUS=$?
set -e
[[ "$DIRTY_STATUS" -eq 2 ]]
grep -Fq 'working tree is not clean' <<<"$DIRTY_OUT"

# A clean Git checkout passes identity checks and reaches the (deliberately absent) QEMU preflight.
CLEAN="$TMP/clean"
make_tree "$CLEAN"
git -C "$CLEAN" init -q
git -C "$CLEAN" config user.email test@example.invalid
git -C "$CLEAN" config user.name 'LARATIVA test'
git -C "$CLEAN" add .
git -C "$CLEAN" commit -qm 'test fixture'
set +e
CLEAN_OUT="$(QEMU=missing-qemu-for-test bash "$CLEAN/tools/run_larafs_elf_reboot_qemu.sh" 2>&1)"
CLEAN_STATUS=$?
set -e
[[ "$CLEAN_STATUS" -eq 2 ]]
grep -Fq 'missing-qemu-for-test is not installed or not in PATH' <<<"$CLEAN_OUT"

printf 'PASS: LaraFS runner rejects missing Git identity and dirty trees; clean Git identity reaches QEMU preflight.\n'
