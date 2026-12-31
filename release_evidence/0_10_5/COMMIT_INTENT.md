# Commit intent — LARATIVA OS 0.10.5 Task 2

Continue directly from Task 1 commit `a00aaa3c7010eb8a0800d9982d31d5e41f8c5463`.

Add a bounded VFS-to-static-PIC-ELF path: regular files only, 1 MiB maximum, complete kernel-buffer read before parse, short/error read and inode/size-change rejection, and common transient-buffer cleanup. Add host regression coverage for the requested malformed/missing cases. Add a two-boot disposable LaraFS QEMU gate in which the first boot writes/flushes/readbacks a zero-filled preallocated ELF extent and the second boot reloads it through VFS and executes the ring-3 fixture.

Do not claim QEMU runtime acceptance from this workspace: QEMU/OVMF are unavailable here. Keep the runner and CI workflow wired for an environment with QEMU+OVMF.
