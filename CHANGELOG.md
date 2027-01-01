## Prototype 0.10.7 — M10 Ring-3 Memory Boundary Hardening

- Audit inherited PML4 page-table mappings before publishing a process address-space root; reject effective USER mappings outside the selected private slot and malformed/cyclic page-table walks.
- Copy inherited kernel/firmware PML4 entries supervisor-only.
- Make generic kernel VMM mapping APIs supervisor-only; use process-specific USER map/protect APIs confined to the private PML4 slot and W^X.
- Calculate effective U/S, RW and NX permission across all page-table levels.
- Add consistent `[SECURITY]` events for address-space audit denial, mapping denial, invalid syscall WRITE pointers, and ring-3 faults; terminate the offending task while keeping the kernel scheduler available.
- Add opt-in ring-3 negative-test fixtures, omitted from normal builds.
- No file permissions/capabilities, IPC syscall, GUI process split, Secure Boot, IOMMU/DMA isolation, network/USB feature or physical-hardware security claim is included.
- QEMU/OVMF acceptance is pending until evidence is produced for the exact implementation commit; hardware acceptance remains separate.

## Task 3 preparation — packaging and fixture hygiene

- Git bundle checksum sidecars are generated from the export directory using a relative bundle filename, so `sha256sum -c` continues to work after the package folder is moved.
- The ELF reaper fixture generator writes its generated C/header only under `build/` by default and supports an explicit `--output-dir` for isolated host tests. Linux and Windows stress builds compile the generated source from `build/`; the generated C/header were removed from the tracked `kernel/process/` tree.
- Added regression coverage for relocating a bundle directory and for default/temporary fixture output paths. This is Task 3 preparation only; no new kernel feature or Task 3 acceptance scope is claimed.

## Prototype 0.10.6 — Exact EFI replay and package integrity (review correction)

- The LaraFS two-boot runner accepts an exact prebuilt EFI only through `LARAFS_ELF_REBOOT_EFI`; it deliberately ignores `ELF_REAPER_EFI`, which belongs to the separate reaper-stress runner.
- The runner refuses missing Git metadata, invalid HEAD identities, and dirty working trees before starting a VM. A PASS can no longer be emitted with an empty `source_commit`.
- The ELF smoke generator emits a binary-only fixture by default. Linux and Windows build scripts place optional generated C under `build/`, and exact-EFI mode never writes a C file under `kernel/`.
- The release packager now builds and exports both the default and LaraFS/VFS ELF 0.10.6 EFI candidates, an EFI SHA-256 manifest, the source ZIP and sidecar, the full-history Git bundle and checksum, toolchain manifests, and a package manifest.
- `tools/run_larafs_elf_reboot_qemu.sh` accepts an exact prebuilt EFI via `LARAFS_ELF_REBOOT_EFI`; when set, the runner does not invoke `build.sh` or replace the supplied EFI.
- The two-boot runner snapshots the disposable NVMe image before boot 1, between boots, and after boot 2. It prints and writes all three SHA-256 values, then requires the post-boot-1 and post-boot-2 disk bytes and hashes to match.
- Added a reusable ZIP SHA-256 sidecar helper. The release packager creates a `.sha256` file for every ZIP in its output directory, and the helper supports any number of ZIP paths.
- Added host regressions for disk snapshot verification, exact-EFI gate contracts, ZIP sidecar generation/checking, and invalid archive rejection.
- QEMU/OVMF was not run in this workspace; this review correction does not claim a new runtime PASS. Claude previously reported the 0.10.5 exact-EFI two-boot PASS as external evidence.

## Prototype 0.10.5 — LaraFS/VFS ELF execution (Task 2)

- Added a VFS ELF entry point with a strict 1 MiB maximum file size and regular-file/path validation.
- Reads the complete VFS file into transient kernel pages before calling the static PIC ELF64 parser; rejects empty, short, failed, replaced, or size-changed files.
- Releases the temporary file buffer through a common cleanup path after spawn success or failure and emits an explicit fault marker if page release fails.
- Added host tests for valid, missing, truncated, oversized, non-ELF, directory, I/O-error, inode-replacement, allocation-failure, and invalid-path cases.
- Added a disposable two-boot LaraFS QEMU gate: boot 1 writes/flushes/readbacks an ELF fixture; boot 2 verifies the same disk, loads through VFS, and executes the ring-3 smoke fixture.
- Local source/build/host/static checks pass. QEMU+OVMF is unavailable in the current workspace, so two-boot runtime acceptance is pending and is not claimed.

# LARATIVA OS Changelog

## Prototype 0.10.4 — Retry transient clock-gate outliers for Task 1

- The normal boot clock/LAPIC comparison now permits up to three independent measurement windows. A transient outlier no longer disables NVMe after a single sample.
- Every attempt logs its ordinal, source, elapsed time, LAPIC tick count, expected time, spin count, result, and failure reason.
- Every attempt retains its own monotonic deadline and hard spin watchdog; NVMe remains disabled if all three attempts fail.
- The existing clock success marker is preserved for the Task 1 QEMU runner. The release validator runs the ELF reaper stress QEMU gate three times.
- No Task 2 or later functionality is included.
- Local QEMU/OVMF runtime remains NOT RUN; three consecutive successful runs are still required.

## Prototype 0.10.3 — Complete ELF Reaper Boot-Task Drain

- Stress baseline now waits for both process ownership records and scheduler task records created before the stress task. A user task remains pending until the scheduler has reclaimed its address space, guarded kernel stack, and marked its slot unused.
- The exclusive task-ID boundary is captured from the current stress task; `kernel.c` creates demo/ELF boot processes before it.
- The QEMU runner now requires an explicit scheduler-resource-drain marker before accepting warm-up or baseline markers.
- Added static regression checks for the scheduler task drain and boot creation order.
- No other task in the user's 10-task queue was started.
- QEMU runtime remains NOT RUN in this workspace because QEMU/OVMF are unavailable.

## Prototype 0.10.2 — ELF Reaper Baseline Fix

- Drain all boot-created user-process ownership records before reaper warm-up and free-page baseline capture; drain has tick and yield watchdogs.
- Require warm-up process ownership to be fully reclaimed before taking baseline.
- Upgrade the 1,000-cycle ELF fixture to validate initialized RW data, zeroed BSS on both pages, write/readback, and syscall-yield preservation for every child. The runtime gate rejects a per-process failure marker.
- Document the intentional limit of 16 concurrent user processes (32 scheduler slots include kernel/desktop tasks).


## Prototype 0.10.1 — First-Process ELF and Multi-Page Reaper Stress

- Fixed the first-process ELF loader ordering: the process address space is now created and recorded before querying the dynamically selected user-region base. This specifically covers a boot where no ring-3 demo process has selected the user PML4 slot yet.
- Added differentiated `[ELF-FAIL]` diagnostics for invalid arguments, missing NX, full ownership table, ELF parser rejection, address-space creation, user-region selection, PT_LOAD allocation/mapping/copy, stack allocation, scheduler capacity and incomplete rollback.
- Increased the fixed scheduler task table from 8 to 32 slots to support combined IPC, desktop, demo, first-process and stress configurations. VMM address spaces/process ownership remain bounded at 16.
- Added an explicit `LARATIVA_ELF_LOADER_FIRST=1` build mode. The QEMU ELF runner now skips demo ring-3 tasks and requires the first-user-process marker before the ELF load and user-mode success marker.
- Added a quiet static PIC multi-page ELF fixture that exits through the user syscall ABI. An opt-in ELF reaper stress mode performs 1,000 create/exit/reap cycles and verifies free physical memory returns to the post-warm-up baseline.
- Added `run_elf_reaper_stress_qemu.sh` to the release orchestrator and required CI workflow. Linux and PowerShell build scripts expose matching opt-in flags and include the generated fixture only in the stress build.
- Added host validation for the quiet multi-page ELF fixture, source-ordering contracts, first-process gating, failure diagnostics, and scheduler task capacity.
- Local tests: host suite PASS; source/static validation PASS; Clang Static Analyzer PASS (no diagnostics); default, first-process smoke, and ELF-reaper stress EFI configurations all compile. QEMU is not installed in this workspace, so the first-process and 1,000-cycle ELF runtime gates were attempted but stopped with exit code 2 before boot. No runtime PASS is claimed for 0.10.1.

## Prototype 0.10.0 — Static PIC ELF64 Loader Foundation

- Added a bounded ELF64 `ET_DYN` static position-independent loader for x86-64. The initial contract deliberately excludes `PT_INTERP`, `PT_DYNAMIC`, relocation sections, TLS, executable GNU stack, unknown program-header extensions, and `ET_EXEC`; it is not a general Linux ELF loader.
- Added strict checks for ELF identity/version, header/program-header/section-header bounds, integer overflow, file and memory sizes, user-region limits, load-bias alignment, page overlap, W^X permissions, and a file-backed executable entry point.
- Added per-page ownership and rollback for partially loaded images. PT_LOAD pages are zeroed before file bytes are copied, so BSS is zero-filled. User stacks are RW/NX with an unmapped guard page; code and data permissions are distinct.
- Added a generated ring-3 ELF smoke fixture with RX code, RW data, a two-page BSS range, a syscall that verifies BSS zeroing, and an exit syscall. The fixture is included only when `LARATIVA_ELF_LOADER_SMOKE=1`; normal EFI builds do not include the test image.
- Added malformed-ELF host tests for wrong class/machine/type, bad ABI version, truncated/out-of-range headers, overflows, invalid alignment/load-bias, overlapping pages, W+X, invalid entry, dynamic/interpreter/relocation metadata, and bad section-name indexes.
- Hardened the LAPIC clock-validation gate: normal boot compares against 100 ticks (~1 second), dedicated QEMU clock tests retain 1,500 ticks (~15 seconds), and both paths have independent deadline and spin watchdogs. The gate no longer waits indefinitely for its own timer IRQ.
- Added `tools/run_elf64_loader_qemu.sh`, requiring the exact boot log to show loader creation and the ring-3 success marker after RX/RW mapping and BSS verification. Added a 0.10.0 release orchestrator and GitHub Actions workflow that require clock, baseline, ring-3, reaper, H1, H2, LaraFS persistence and ELF-loader runtime suites.
- Local workspace validation: clean default EFI build, host regression tests, ELF parser/fixture tests, static source checks, Linux/Windows source-list parity, and Clang Static Analyzer pass. QEMU/OVMF are unavailable in this workspace; no 0.10.0 boot or ELF runtime PASS is claimed here. GitHub Actions is configured but has not been pushed or triggered.
- Loader scope: only bounded static PIC `ET_DYN` images with no relocations or dynamic metadata. Reaper expansion to multi-page images, multiple simultaneous children, user-fault exits and mid-load rollback must pass QEMU stress before an ELF loader is considered complete. Hardware, SMP and power-failure behavior remain untested; NVMe writes stay default-disabled.

## Prototype 0.9.3 — ACPI PM Timer Fallback and Reaper Stress Gate

- Added ACPI FADT PM timer discovery from legacy `PM_TMR_BLK` and System-I/O `X_PM_TMR_BLK` GAS. The parser validates table length, port range, timer width, GAS address space, bit offset and access size. The clock prefers calibrated invariant TSC, then falls back to the 24/32-bit ACPI PM timer at 3,579,545 Hz.
- Added PM timer wrap accumulation under interrupt exclusion and updates it on every local APIC periodic timer interrupt so a 24-bit counter remains monotonic across idle periods. NVMe command and CAP.TO deadlines can now operate on QEMU TCG even when invariant TSC is not advertised, provided firmware exposes a usable ACPI PM timer.
- Added host tests for 24/32-bit wrap arithmetic, fixed-frequency conversion, synthetic FADT legacy/extended descriptors, invalid widths, truncated table and unsupported GAS.
- Added a reaper-only fast user demo build: one CPL3 yield followed by exit. Normal ring-3 demo remains unchanged with its original 16 yield calls. The 1,000-cycle runner default timeout is 600 seconds and remains configurable, allowing slower TCG runners to complete the unmodified stress semantics.
- Corrected process diagnostics that previously printed literal `\\n` text instead of line breaks.
- Added toolchain identity output (`build/TOOLCHAIN.txt`) to Linux and Windows builds so EFI hash differences can be compared against exact Clang/LLD versions. `/Brepro` remains enabled.
- Added `.github/workflows/larativa-0-9-3-runtime.yml` and `tools/validate_release_0_9_3.sh` to require host/static checks, baseline UEFI boot, three ring-3 variants, 1,000-cycle reaper, H1 timeout/bad-CID, H2 IRQ fallback modes and two-boot LARAFS persistence.
- Workspace validation: clean EFI build, all host tests, full static/source validators, build-source parity, and Clang Static Analyzer including ACPI/APIC clock code pass. QEMU/OVMF are unavailable in this workspace, so runtime acceptance is pending CI or external VM evidence.
- NVMe write remains disabled by default; persistent-write tests must use a disposable virtual disk. No journal/COW or power-loss recovery is claimed.

All release history is maintained in this file. Historical milestone notes are consolidated here to avoid competing changelog documents.

## Prototype 0.9.2 — Process Reaper and Runtime Acceptance Gates

- Added explicit ownership records for user code pages, user stack pages, process page-table roots, and guarded kernel stacks.
- Added process teardown that unmaps owned user pages first, destroys only the process-owned user page-table subtree/root, frees owned physical pages, and releases the guarded kernel stack only after it is no longer active.
- Added deferred cleanup from bootstrap idle context, retryable orphan records for partial spawn rollback, and task/guarded-stack slot reuse only after successful reclamation.
- Added an opt-in 1,000-create/exit-cycle process-reaper stress test that compares free physical bytes with a post-warm-up baseline. QEMU runtime for this new stress path remains pending in this workspace.
- Replaced NVMe controller-ready spin-count waits with a monotonic invariant-TSC clock calibrated against PIT and a timeout derived from NVMe CAP.TO. Command-completion waits use a separate monotonic software timeout. Writes remain default-disabled.
- Added H1 NVMe timeout/bad-CID fault-injection builds and H2 all/keyboard-only/mouse-only I/O APIC route-failure builds.
- Strengthened H2 QEMU acceptance: the runner now requires serial markers proving the expected IRQ route failure was injected before accepting F3 delivery through PS/2 polling fallback.
- Added a two-UEFI-boot LARAFS persistence runner using one disposable virtual NVMe image; the first boot writes/flushes a same-size marker, and the second boot verifies it. Host tests also save and reload the same disk image from separate processes.
- Expanded release validator and GitHub Actions to require baseline UEFI boot, three ring-3 variants, 1,000-cycle reaper, H1 timeout/bad-CID, H2 route-failure variants, and LARAFS two-boot persistence.
- Added `/Brepro` to both Linux and Windows EFI linker invocations, and a source-contract check, to make PE timestamp generation deterministic and reduce avoidable hash variation between repeated builds with the same toolchain/input.
- Workspace validation: clean Clang/LLD build, full host tests, all source/static contracts, 44-source Linux/Windows build parity, and focused Clang Static Analyzer pass. QEMU/OVMF are unavailable in this workspace, so the new 0.9.2 runtime gates are configured but not run here.
- Safety: NVMe write remains disabled by default; the persistence runner uses only a disposable VM image. LARAFS v1 has no journal/COW or power-loss recovery. IOMMU-present systems fail closed until IOMMU domain mappings are implemented.

## Prototype 0.9.1 — Critical Review Fixes (C1/C2/H1/H2)

- **C1 PML4 selection:** choose a genuinely unused lower-half PML4 slot from the active kernel/firmware root at runtime; reserve diagnostic slot 128; derive per-process code/stack VAs from the selected slot instead of assuming PML4[1] or PML4[2] is free.
- **C2 ring-3 resume:** allow an interrupt frame to end exactly at the task kernel-stack top; for user tasks validate only the kernel-owned CS/SS selectors and stack/frame bounds, leaving user RIP/RSP/RFLAGS to be handled at CPL3. Kernel-task frame validation remains strict and invalid frame rejection logs before stopping.
- **H1 NVMe timeout:** assign unique non-zero command IDs, verify completion CID/SQID/SQ-head, quarantine the queue on timeout or mismatched completion, request controller disable, revoke PCI bus mastering, and retain a private persistent DMA bounce page instead of exposing caller buffers to late DMA.
- **H2 desktop idle fallback:** block the desktop only when every detected PS/2 device has an active I/O APIC route. Polling-only devices keep the desktop on timer-backed `sti; hlt` fallback.
- Normalized desktop F1–F3/Tab/Esc keycodes across PS/2 set-1 and USB HID; corrected USB HID positive-Y cursor movement to screen-down.
- Added xHCI ring occupancy/dequeue accounting and explicit reclaim; full rings reject pushes rather than overwriting in-flight TRBs.
- DHCP replies must match expected transaction ID and client hardware address. TCP RST is accepted only for an exact receive sequence in synchronized states or a matching ACK in SYN-SENT.
- Added regression tests and `tools/run_m10_ring3_qemu.sh` for three user-mode variants: yield/exit, timer-preempted loop, and deliberately zeroed user RSP. QEMU/OVMF runtime could not be run in this workspace and remains a required gate.
- Process-page-table/stack reclamation, full DNS CNAME resolution, USB controller enumeration, NIC packet I/O/TLS, NVMe persistent-write/reboot tests, SMP, and physical-hardware tests remain incomplete.

## Prototype 0.9.0 — M9–M14 Hardware and OS Foundations

- **M9 input:** added PS/2 keyboard IRQ1 and mouse IRQ12 routing through I/O APIC, with bounded interrupt draining, a bounded SPSC event queue, scheduler wake-up, and desktop blocking while idle. PS/2 polling remains a fallback; runtime IRQ delivery/wakeup is not yet verified in this workspace.
- **M10 user mode:** added a two-process ring-3 proof-of-concept with separate address-space roots and user pages, CR3/TSS stack switching, `int 0x80` syscalls (`exit`, `write`, `getpid`, `yield`), user-pointer checks, and termination of ordinary user-originated exceptions. Demo creation fails closed when CPU NX is unavailable. This is not a general ELF loader or complete process lifecycle.
- **M11 storage:** added opt-in NVMe write/flush, block read-modify-write, and bounded LARAFS in-place writes to existing files without changing file size or metadata. Writes remain disabled by default; writes extending beyond EOF are rejected rather than silently truncated. Partition management, metadata journaling/COW, create/delete/resize, reboot persistence and crash recovery remain unimplemented.
- **M12 USB:** added USB HID boot keyboard/mouse report decoders and a software xHCI transfer-ring primitive with Link TRB and cycle-bit handling. xHCI controller initialization, device enumeration, descriptors, interrupt/event rings and hotplug remain unimplemented.
- **M13 network:** added bounded DHCP option parsing, DNS A-response parsing with compression-pointer checks, and a limited TCP connection state core. Network initialization explicitly reports packet I/O and TLS disabled. No virtio-net/e1000 RX/TX driver, full TCP data plane, TLS, or HTTPS is enabled.
- **M14+ hardware foundations:** added a contiguous DMA-page allocator that checks address masks/mappings and refuses operation when an IOMMU is present without domain support; added AC'97 BDL descriptor construction. Wi-Fi radio, audio controller streaming, DMA completion and GPU acceleration remain unimplemented.
- Added host regression tests and source-contract checkers for M9–M14; extended the full validator and Clang static analysis to cover new foundations.
- Added build-source parity validation and unique source-path object names to the Linux Clang build to avoid basename collisions.
- Updated README, roadmap, architecture and status documents to distinguish source/host/static PASS from unverified device runtime. QEMU/OVMF and PowerShell are unavailable in the current build workspace, so Windows parity and hardware runtime tests remain pending.

## Prototype 0.8.5 — M8.5 Desktop & Release Polish

- Corrected the 5x7 `/` glyph bitmap so slash characters render in the intended top-right to bottom-left direction; added pixel-level host regression coverage.
- Replaced the unconditional `SYSTEM READY` label with state derived from the internal service manager. The top bar now reports `SYSTEM DEGRADED` when any registered service is not `RUNNING`, or `STATUS UNKNOWN` when no service state is available.
- System Overview now displays actual `STORAGE`, `LARAFS`, and `VFS` service states, including `DEGRADED`, `FAILED`, and `BLOCKED`.
- Reduced periodic scheduler diagnostics from once per second to once every five seconds; the one-time runtime self-test PASS marker remains explicit.
- Consolidated milestone history into this single changelog.
- Kept PS/2 input polling as an explicitly documented limitation. Interrupt-driven input is deferred to M9; USB HID/xHCI is deferred to M12.
- No new Wi-Fi, audio, GPU, or networking hardware features were added. Existing M8 protocol/browser/audio/GPU code remains experimental foundation only.
- Host tests and static validation are required for this polish package. The QEMU/OVMF result described by the user from an independent Claude run is recorded as an external test report; its serial/QEMU logs and tested EFI hash were not attached here, so this package does not claim independent reproduction of that runtime result.

## Prototype 0.8.4 — M8.4 Scheduler Context Diagnostics

- Added task guarded-stack bounds validation before restoring non-bootstrap task frames.
- Added task stack/frame/RSP/RIP/entry/RFLAGS diagnostics and explicit interrupt-safe task entry.
- Corrected the x86-64 long-mode interrupt frame to 176 bytes: 15 saved GPRs, vector, error code, RIP, CS, RFLAGS, RSP, and SS. The obsolete 160-byte layout is rejected.
- Synthetic task contexts populate RSP and SS; compile-time assertions cover all 22 qwords and register offsets.
- Saved frames are validated before dereference; checks cover guarded-stack bounds, ring-0 code selector, RFLAGS fixed bit, disallowed IOPL/NT/VM flags, canonical RIP, and Microsoft x64 entry alignment/shadow space.
- Exception diagnostics use the architectural RSP/SS frame values.
- Runtime self-test requires at least 8192 context switches, non-zero execution counters for workers A and B, and exact IPC sender/type/payload validation.
- Added scheduler-context checker, focused analyzer, QEMU/OVMF TCG runner, release gate, and GitHub Actions workflow.
- External runtime report relayed by the user: Claude reports QEMU+OVMF self-test PASS, more than 11,000 switches without panic, desktop visible, and F3 opening the browser. The test logs and EFI SHA-256 were not included in the report provided in this conversation; treat this as externally reported rather than independently reproduced in this workspace.

## Prototype 0.8.3 — M8.3 Firmware CR0.WP Handoff

- Read and log the CR0 state inherited from UEFI before VMM page-table changes.
- Clear and verify an inherited CR0.WP bit during bootstrap.
- Re-enable CR0.WP only after PE section protection and writable paging-structure mappings complete.
- Add a static regression check for the firmware-to-kernel CR0.WP handoff.

## Prototype 0.8.2 — M8.2 Deferred Supervisor Write-Protection

- Defer CR0.WP until PE section protections have explicitly restored writable permissions to the image `.data`/`.bss` region.
- Walk the active four-level page-table tree and make paging-structure identity mappings writable before enabling CR0.WP; rescan for page tables created while splitting huge mappings.
- Add source checks for deferred CR0.WP ordering and writable page-table identity mappings.

## Prototype 0.8.1 — M8.1 Page-Table Fix

- Update `ensure_table()` to compute parent-entry flags and only write the entry if the value changes, avoiding redundant read-modify-write operations against inherited UEFI page-table mappings.
- Add a regression source check for parent-entry updates.

## Prototype 0.8 — M8 Network, Audio, GPU & Browser Foundations

- Added Ethernet II, ARP, IPv4 checksum/bounds, and UDP packet parsers plus PCI Ethernet/Wi-Fi inventory and common e1000 candidate identification.
- Added bounded 802.11 beacon/probe-response and SSID information-element parser; no Wi-Fi radio/firmware driver is enabled.
- Added stereo S16 software PCM mixer, HDA/AC'97 discovery, and bounded legacy PIT/PC-speaker tone API; hardware PCM DMA playback is not enabled.
- Added PCI display-controller/vendor diagnostics and GOP software framebuffer backend reporting; GPU hardware acceleration is not implemented.
- Added native local HTML text preview, HTTP/HTTPS URL validation, HTTP response header parser, and Browser desktop window on F3/taskbar WEB.
- Added M8 host tests for network protocols, Wi-Fi management frames, audio mixer, and browser parsing.
- These are protocol/parser/software foundations, not complete hardware support. NIC DMA, Wi-Fi association, HDA/AC'97 PCM, GPU command submission, live TCP/TLS browsing, and related device paths remain unimplemented or unverified.

## Prototype 0.7 — M7 Native GUI & Desktop

- Added UEFI GOP discovery before `ExitBootServices`; framebuffer geometry, format, and size are validated and passed to the kernel.
- Added direct-framebuffer graphics with RGB/BGR conversion, identity-map validation/mapping, clipping, lines, software alpha blend, and a built-in 5x7 bitmap font.
- Added software desktop compositor with top bar, taskbar, cursor, z-order, System Overview, and File Browser windows.
- Added window focus, title-bar drag, close controls, taskbar activation, and F1/F2/Tab/Esc shortcuts.
- File Browser queries current VFS `/tmp` contents.
- Added PS/2 polling initialization and set-1 keyboard/three-byte mouse event parsing; keyboard/mouse IRQ remains disabled.
- Registered desktop as a scheduler task after M6 services initialize; idle task loops use interrupt waits.
- Added graphics and input host tests. USB HID/xHCI is not implemented.

## Prototype 0.6 — M6 Filesystem & System Services

- Added read-only block service over the NVMe one-block read API, using a page-aligned bounce buffer for byte-range reads.
- Defined LARAFS v1: fixed 4096-byte blocks, 128-byte inodes, CRC32 metadata validation, contiguous file extents, and read-only mount/stat/list/read.
- Added volatile tmpfs with bounded paths/files, page-backed data, create/mkdir/read/write/list/stat/unlink.
- Added VFS namespace with optional read-only LARAFS root and writable `/tmp`; persistent path mutations are rejected.
- Added boot-time internal service manager with dependency order and RUNNING/DEGRADED/FAILED/BLOCKED states.
- Added host tests for LARAFS validation/read, tmpfs CRUD, and VFS mount routing/write policy.
- Added disposable LARAFS image generator for isolated UEFI VM tests.

## Prototype 0.5 — M5 Device Discovery

- UEFI loader finds ACPI 2.0 RSDP / ACPI 1.0 fallback and passes it to kernel before `ExitBootServices`.
- ACPI parser validates RSDP and SDT checksums and extracts XSDT/RSDT, MADT, and MCFG data.
- PCIe ECAM enumeration and legacy CF8/CFC PCI fallback added.
- Device inventory captures PCI IDs, class codes, BARs, interrupts, and PCIe capability.
- I/O APIC discovery and routing API added; all redirection entries masked by default.
- NVMe controller/namespace identify path and single-block read-only API added.
- Hardware diagnostic report and M5 source/static validator added.

## Prototype 0.4 — M4 APIC, Scheduler & IPC Foundations

- Added local APIC / I/O APIC discovery and interrupt routing groundwork.
- Added timer-driven round-robin scheduler and per-task bounded IPC mailboxes; runtime acceptance is gated by the M8.4 QEMU test.

## Prototype 0.3 — M3 Memory Management

- Added physical frame allocator, virtual memory/page-table helpers, guarded stacks, and memory diagnostics.

## Prototype 0.2 — M2 Kernel Core

- Added x86-64 GDT/TSS/IDT, exception and interrupt stubs, serial diagnostics, and kernel bootstrap.


## 0.9.4 — PM Timer Accuracy and NVMe Clock Gate

- Corrected PM timer width decoding: FADT TMR_VAL_EXT is authoritative; X_PM_TMR_BLK GAS is validated as a 32-bit register access.
- Added three-read wrap-aware PM timer sampling.
- Added 15-second / 1,500-tick LAPIC cross-check with 5% tolerance before NVMe can initialize.
- Added independent hard poll ceilings to NVMe controller-ready and completion loops.
- Corrected duplicate `0x` serial formatting.
- Reaper fast demo now requires explicit stress-build mode on Linux and Windows.
- CI pins LLVM 17.0.6 and requires all QEMU suites to observe the clock accuracy PASS marker.