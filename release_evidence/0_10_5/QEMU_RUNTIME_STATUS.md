# QEMU runtime status — LARATIVA OS 0.10.5 / Task 2

Status: **NOT RUN in this workspace**.

`bash tools/run_larafs_elf_reboot_qemu.sh` was invoked and exited with code 2 before starting a VM:

```text
ERROR: qemu-system-x86_64 is not installed or not in PATH.
```

`qemu-system-x86_64` is unavailable on PATH and no OVMF firmware image was found under `/usr/share`. No QEMU boot occurred, no serial/QEMU log exists, and no Task 2 runtime result is claimed.

The runner is configured to create a disposable 32 MiB LaraFS image, write/flush/readback `/BIN/ELFSMOKE.ELF` during the first UEFI boot, then run a separate second UEFI boot against the same disk and require VFS load, temporary-buffer release and user-mode RX/RW/BSS PASS markers.

Task 2 runtime acceptance remains open until both distinct boots pass on the exact commit and EFI candidate and the serial logs plus toolchain/hash identities are attached. LaraFS v1 has no journal/COW or power-loss recovery; this test is not a crash-consistency test.
