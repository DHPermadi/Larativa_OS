# LARATIVA OS Prototype 0.9.2 — Reaper and Storage Runtime Gates

## Scope

Prototype 0.9.2 responds to the Claude review of 0.9.1. It focuses on process resource reclamation, deterministic NVMe timeout handling, and reproducible runtime acceptance gates. It does not add a general ELF loader or claim that M9–M14 hardware drivers are complete.

## Process lifecycle

- Process records own their user code/stack physical pages, mappings, page-table root and guarded kernel stack.
- Teardown unmaps user pages before releasing physical pages, frees only the process-owned page-table subtree/root, then releases the guarded kernel stack.
- Reaper runs from the bootstrap idle context, never frees the stack currently executing, and returns task slots/guarded-stack virtual slots to their pools only after reclamation succeeds.
- Failed partial spawn rollback remains on a retryable orphan list instead of dropping ownership state.
- An opt-in QEMU stress configuration creates/exits 1,000 processes and compares free physical bytes against a post-warm-up baseline.

## NVMe timeout policy

- Controller-ready waits use a monotonic invariant-TSC clock calibrated against PIT and the NVMe `CAP.TO` field. `CAP.TO` is in 500 ms units for controller-ready transitions; command-completion waits use a separate 30-second monotonic software policy.
- Unique command IDs and completion CID/SQID/SQ-head checks remain in place.
- Timeout or bad completion quarantines the queue, prevents re-use of in-flight DMA buffers, requests controller disable, and revokes PCI bus mastering when possible.
- NVMe write remains default-deny. Initialization refuses bus mastering when an IOMMU table is present and no IOMMU domain mapping exists.

## Runtime acceptance gates

`tools/validate_release_m9_m14.sh` runs, in order:

1. Clean EFI build and all source/static/host/analyzer validation.
2. Baseline UEFI scheduler/IPC boot.
3. Three ring-3 variants (yield/exit, timer-preempted loop, zero user RSP).
4. 1,000-cycle process-reaper stress with free-page baseline equality.
5. H1 timeout and bad-CID NVMe injections on disposable VM media.
6. H2 all/keyboard-only/mouse-only IRQ route failures, with serial proof of the requested injection and F3 polling fallback.
7. LARAFS in-place write/flush, stop VM, boot again with the same disposable NVMe image, and verify the marker.

The GitHub Actions workflow installs QEMU/OVMF and invokes the full release gate. The workflow has not run until pushed to a remote repository and triggered.

## Validation in this workspace

- Clean Clang/LLD EFI build: PASS.
- `tools/validate.sh`: PASS, including all source/static checks, full host tests and Clang analysis.
- Host LARAFS disk-image write followed by a separate process reload/readback: PASS.
- Process reaper 1,000-cycle runtime: PENDING (QEMU/OVMF unavailable here).
- H1/H2 QEMU fault-injection runtime: PENDING (QEMU/OVMF unavailable here).
- LARAFS NVMe two-boot persistence runtime: PENDING (QEMU/OVMF unavailable here).
- PowerShell build, SMP and physical hardware: NOT TESTED.

## Safety boundary

LARAFS v1 has no journal/COW or power-loss recovery. Do not enable write on a host/production disk. The two-boot persistence test uses only a disposable virtual NVMe image. Hardware write remains default-disabled; IOMMU-present systems fail closed.

## Exact default EFI candidate

- `build/BOOTX64.EFI`: 132,096 bytes, PE32+ x86-64 EFI application.
- SHA-256: `6dabba9e68cb6952fb70fc616260f6a86e4b70e398271d6fbb8b4db061f07f73`.
- Both `build.sh` and `build.ps1` pass `/Brepro` to LLD. Two consecutive Linux builds in this workspace produced the same SHA-256. Windows PowerShell build reproducibility remains untested because PowerShell is unavailable here.
- The bootable EFI is a candidate, not runtime-accepted in this workspace; the release gate stops at its first QEMU invocation because QEMU is absent.
