# LARATIVA OS — Current Status (Prototype 0.10.11)


## Prototype 0.10.11 — Two-Room Memory and Fault Isolation Probe (v0.1A)

- **Closure: PASS on QEMU/OVMF only.** The accepted prototype validates two-room memory and fault isolation through a dedicated test-mode probe. It is not a claim of a complete sandbox, hypervisor-equivalent isolation, or enterprise readiness.
- **Source and squash identity:** audited probe branch `larativa-0.10.11-room-isolation-probe` at `056d4d9f652869525130b0a67196fa900ade1546`; squash merge on `main` at `5c2bdc4a33f057f0f10521246f5b81f55d422cde` (PR #1). Both commits resolve to the exact same Git tree `b9a9bebe235c30a1d56937af4032e7df56f9251b`. The source snapshot and the squash snapshot therefore have no file-content or path differences.
- **Runtime scope:** the Two-Room workflow completed three independent QEMU/OVMF boots. Each boot passed the same A1/A2 address and Page Fault checks, kept room B alive, preserved B's canary, and completed replacement room C using a separate root address space.
- **A1 — kernel canary read isolation:** expected and observed fault address `0x000000007E14B0E8`; Page Fault vector 14, error code `0x5` (combined event detail `0x0000000E00000005`). The checker reported exact A1 address and error-code agreement.
- **A2 — room B private canary write isolation:** expected and observed fault address `0x0000008000020000`; Page Fault vector 14, error code `0x6` (combined event detail `0x0000000E00000006`). The checker reported exact A2 address and error-code agreement.
- **Survivor and replacement evidence:** room B emitted `ROOM_B_ALIVE_AFTER_FAULTS` and `ROOM_B_CANARY_UNCHANGED`. Room C emitted `ROOM_C_COMPLETED`; its spawn marker recorded `root_separate_from_B=1`, `old_A_roots_reaped=1`, `victim_canary_mapping_absent=1`, and `dead_A_mapping_absent=1`. The marker identifies C as a replacement task; it does not prove a broader process-identity or capability system.
- **Ordered-log checker:** all 14 negative mutations were rejected:
  1. B dies.
  2. B canary changes.
  3. Marker order is wrong.
  4. A1 address mismatch.
  5. A1 expected marker missing.
  6. A1 error code wrong.
  7. A2 address mismatch.
  8. A2 error code wrong.
  9. Unbound invalid address.
  10. C attribute missing.
  11. C attribute value zero.
  12. C task ID nonnumeric.
  13. C trailing garbage.
  14. C unknown structured attribute.
  
  The workflow emitted `PASS ordered checker negative tests (14 mutations)`.
- **Default build isolation:** the default map contained no room-isolation fixture or query symbols. The default-map checker's synthetic negative tests passed, including rejection of room-isolation symbols and the process-task root/mapping query symbols. The default toolchain manifest was:
  
  ```text
  project-version: 0.10.11
  memory-boundary-test: 0
  room-isolation-test: 0
  ```

### Exact-main and branch workflow evidence

The following runs were completed on the exact squash commit `5c2bdc4a33f057f0f10521246f5b81f55d422cde` unless marked as the source-branch run:

| Workflow | Run | Trigger | Result | Elapsed |
|---|---:|---|---|---:|
| M10 + M3 Guard-Page Fault Acceptance | #34 (53314417011) | push on main | **PASS** | 3m 34s |
| Task 2 LaraFS ELF VFS acceptance | #58 (53314416999) | push on main | **PASS** | 42m 37s |
| Actual Guarded Task Stack Overflow Acceptance | #24 (53314416990) | push on main | **PASS** | 4m 50s |
| Two-Room Isolation Probe | #13 (53321841051) | manual dispatch on main | **PASS** | 3m 24s |
| Two-Room Isolation Probe | #12 (53308282886) | source-branch run on `056d4d9f652869525130b0a67196fa900ade1546` | **PASS** | 2m 48s |

### Acceptance assessment

| Dimension | Result | Boundary |
|---|---|---|
| Small | **PASS** | The dedicated probe and checker are narrowly scoped. |
| Fast | **NOT VERIFIED** | No performance benchmark was run. |
| Strict | **PASS** | The ordered checker rejected all 14 negative mutations. |
| Auditable | **PASS** | Commit/tree identity, workflow runs, boot markers, fault addresses, error codes, default map and manifest are recorded. |
| Hardened | **PASS within the probe boundary only** | This does not establish complete sandbox security or production security assurance. |

### Explicit NOT VERIFIED limits

- Memory scrubbing and physical-page reuse after room teardown.
- Generation and separation of App ID, Room Instance ID, and Process ID.
- Capability-based IPC and its isolation properties.
- DMA/IOMMU isolation.
- SMP behavior and per-CPU isolation.
- Secure Boot behavior.
- Physical hardware behavior; accepted runtime evidence is QEMU/OVMF.
- Performance and scalability benchmarks.
- Completeness of the sandbox/security boundary.
- Enterprise readiness or production certification.

Do not interpret this prototype as a complete sandbox, a hypervisor-equivalent security boundary, or an enterprise-ready isolation platform.

---

## Previous release notes (preserved)

Status membedakan source/build/host/static validation dari runtime QEMU/OVMF dan hardware acceptance. Task 1 dilaporkan pengguna lulus tiga boot pada commit `a00aaa3c7010eb8a0800d9982d31d5e41f8c5463`. Task 2 sebelumnya gagal pada clock accuracy gate di run #11 attempts 1–2 dan run #12; setelah satu perubahan source yang disetujui (watchdog iterasi 100.000.000 menjadi 300.000.000), exact-commit Task 2 run #13 **PASS** pada QEMU/OVMF, termasuk clock 15 detik, H1/H2, LaraFS dua boot, ELF VFS dan tiga stress-run ELF reaper. M10 tetap merupakan acceptance terpisah dan **PASS** pada run #4.

Prototype 0.10.10 actual guarded kernel task-stack overflow detection resmi ditutup dengan **PASS pada QEMU/OVMF**. Main implementation squash: `a2101def4b34f8350bafa194886d63c5d6bd8e5a`; parent baseline: `b57b0040c6eb2408d485098f426c6e41d76459b3`; implementation tree: `6b31e60244e520a1032bcbd4ea48bdb3e3014966`. Overflow acceptance run #8 dan Task 2 run #41 sama-sama PASS pada exact squash commit. Workflow M10 + M3 run #23 tetap **FAIL pada docs identity gate** dan runtime di workflow tersebut **NOT RUN**; karena itu seluruh workflow di main tidak dinyatakan hijau.


## Prototype 0.10.10 — Actual guarded kernel task-stack overflow detection

- **Acceptance: PASS on QEMU/OVMF only.** Implementation squash commit: `a2101def4b34f8350bafa194886d63c5d6bd8e5a`; parent baseline: `b57b0040c6eb2408d485098f426c6e41d76459b3`; implementation tree: `6b31e60244e520a1032bcbd4ea48bdb3e3014966`. The squash contains the final draft implementation and preserves its exact tree.
- **Exact-squash overflow workflow:** Prototype 0.10.10 Actual Guarded Task Stack Overflow Acceptance run #8 (`53260288804`) checked out the exact squash commit and concluded **success**. The job completed all host/static, default-build, desktop, M3, IST, actual-overflow, and M10 Ring-3 gates.
- **Actual positive overflow runtime:** Three independent QEMU/OVMF boots each overflowed task ID `6`, name `stack-overflow-probe`, while its scheduler state was `TASK_RUNNING`. Owner metadata identified stack kind `task-kernel-stack`, allocation tag `task-kernel-stack`, owner ID/name `6/stack-overflow-probe`. Usable stack bounds were `[0xFFFF900000037000,0xFFFF90000003B000)` (16 KiB); low guard `0xFFFF900000036000`; high guard `0xFFFF90000003B000`.
- **Fault evidence in each positive boot:** Page Fault vector 14, error code `0x2`; CR2 and saved RSP both equalled `0xFFFF900000036EE8`, proving the faulting write addressed the active task's low guard. Faulting RIP was `0x000000007E142E57`. Handler RSP was `0xFFFF90000000AF28`, inside IST4 range `[0xFFFF900000007000,0xFFFF90000000B000)`.
- **Positive markers and fail-closed behavior:** Each boot emitted exactly one `[PASS] ACTUAL_STACK_OVERFLOW_DETECTED` marker and then `[PANIC] ACTUAL_STACK_OVERFLOW_FAIL_CLOSED`. The fail-closed panic was the final serial output. No task resume, scheduler reaper, stack cleanup, Double Fault, or triple fault occurred after the overflow.
- **Positive accounting:** Each boot recorded free memory `2100637696` before and `2100621312` after probe-task creation; allocation count changed from `160` to `161`; active `task-kernel-stack` allocation-tag count changed from `5` to `6`. The 16,384-byte free-memory delta corresponds to four usable 4 KiB stack pages. The task stack remains allocated at fail-closed panic; no post-fault reclamation was attempted.
- **Negative runtime:** Two independent QEMU/OVMF negative boots passed. The wrong-owner case wrote to another task's low guard; the active-high-guard case wrote to the current task's high guard. Both reached the generic guarded-stack/Page Fault panic path and emitted neither `ACTUAL_STACK_OVERFLOW_DETECTED` nor `ACTUAL_STACK_OVERFLOW_FAIL_CLOSED`.
- **Regression gates on overflow run #8: PASS.** Host synthetic classifier; static source contracts; Linux/Windows build-source parity; default EFI isolation from test task/probe/markers; desktop QEMU/OVMF; M3 three-positive plus expected-panic negative; IST three-positive plus CR2-mismatch negative; and M10 Ring-3 boundary QEMU/OVMF regression.
- **Task 2 exact-squash workflow:** Task 2 run #41 (`53260288807`), job `release-gates`, checked out the same exact squash commit and concluded **success**. Its full release gates included LaraFS validation and persistence, ELF64 loader and LaraFS-to-VFS ELF execution, M8.4 scheduler/context-switch and IPC, Ring-3 variants, three 1,000-cycle ELF process-reaper runs, NVMe H1 timeout/bad-CID fault injection, H2 IRQ fallback variants, and two-boot persistence checks.
- **Overflow evidence artifact:** `larativa-0-10-10-actual-stack-overflow-evidence`, artifact ID `18450452143`, size `2198415` bytes, SHA-256 `564986d56aed88a9b26dbe2a7b63a1a81c8782c207f43655756757c412e9d046`, 170 ZIP entries. The uploaded ZIP digest matched GitHub and the archive passed ZIP integrity testing. The artifact does not contain a complete SHA-256 manifest covering all 170 entries.
- **Task 2 evidence artifact:** `larativa-os-0.10.5-task-2-runtime-evidence`, artifact ID `18451797651`, size `15044811` bytes, SHA-256 `650394b1c9fead47b68ab95311a758875754e973aeb2e0c5072b800c3e509544`, 4,863 ZIP entries. The uploaded ZIP digest matched GitHub and ZIP integrity testing passed. The archive contains 40 `SHA256SUMS.txt` manifest files with 80 checksum records: 54 references were verified against files available in the artifact; 26 historical references point to external files not bundled in the archive. The root Task 2 `BOOTX64.EFI` SHA-256 is `ceeb763ac15a95c18448da4e9e046e37113f50aa986b01f7fe1dc7c52387c877`. A separate `boot_usb` EFI copy was not independently verified from this archive.
- **M10 + M3 legacy workflow limitation:** Run #23 (`53260288757`) on the exact squash commit concluded **failure** at `Initialize exact-commit evidence`. That workflow still pins `BASE_COMMIT=9df07b95301eac095cf7b1376a7accf895e49a3e`. The commit `9df07b...` is an ancestor of main, but `docs/STATUS.md` legitimately changed after it in the Prototype 0.10.9 documentation commit `b57b0040c6eb2408d485098f426c6e41d76459b3`. Therefore its `git diff --quiet "$BASE_COMMIT" "$GITHUB_SHA" -- docs/STATUS.md` identity check returned nonzero. Runtime steps in run #23 were **NOT RUN**; this failure is not a runtime M3/M10 result. The workflow baseline has not been changed here, and the repository's complete main workflow set is not claimed green.
- **Scope limitations / NOT VERIFIED:** This PASS applies only to QEMU/OVMF. Actual overflow recovery or kill-and-resume is not implemented or verified; the accepted behavior is fail-closed panic. Real Double Fault delivery is not verified (only the existing TSS/IDT/IST configuration); SMP and per-CPU TSS, physical hardware, Secure Boot, and DMA isolation remain **NOT VERIFIED**. Clang Static Analyzer is a separate release step and was not part of Task 2 run #41.

## Prototype 0.10.9 — Dedicated Exception Stack and IST Foundation

- **Acceptance: PASS on QEMU/OVMF only.** Implementation squash commit: `8415c82924382d6c53ef044cadbabe8963f0f145`; its parent baseline: `9df07b95301eac095cf7b1376a7accf895e49a3e`. Final pre-promotion draft commit: `c8dfa6f0f37bdff159aca727ace267d630316f17`; draft tree: `062f6c01ca53675fc96e2de683e7faf254232d2a`.
- **IST configuration:** Page Fault vector 14 uses IST4; Double Fault vector 8 uses IST1. Each dedicated stack has four usable 4 KiB pages (16 KiB), low/high guard pages, and a distinct persistent allocation tag: `ist-page-fault` and `ist-double-fault`. IST setup is performed after allocator/VMM initialization and before scheduler start.
- **Positive QEMU/OVMF runtime:** Three independent positive boots passed. Each emitted the exact `IST_FOUNDATION_CONFIG`, `IST_FOUNDATION_ACCOUNTING`, `IST_FOUNDATION_PF_SWITCH`, `IST_FOUNDATION_RECOVERY`, and `IST_FOUNDATION_ACCEPTANCE` PASS markers. The PF handler RSP was inside IST4: `handler_rsp=0xFFFF90000000AF28`, with IST4 range `[0xFFFF900000007000, 0xFFFF90000000B000)`; saved RSP `0x000000007FF104E8` was outside IST4. Accounting confirmed four pages per stack, two guards per stack, both allocation tags, and retained allocations.
- **Negative QEMU/OVMF runtime:** One CR2-mismatch expected-panic boot passed its negative acceptance. Expected CR2 `0xFFFF900000006010` differed from probe/panic CR2 `0xFFFF900000006000`; probe/panic RIP was `0x000000007E146CE0`. The existing Page Fault panic path was reached (vector 14, error code 0). The negative boot emitted neither IST recovery nor IST acceptance marker.
- **M10 exact-squash workflow:** Run `53235855337`, conclusion **success**, on implementation commit `8415c82924382d6c53ef044cadbabe8963f0f145`. All five evidence verdicts passed: host-static, desktop, ring-3 boundary, guarded-stack/M3, and IST foundation. Host/synthetic regressions, Linux/Windows build-source parity, default EFI test-mode isolation, desktop QEMU/OVMF, Ring-3, and M3 guarded-stack acceptance passed. Artifact `larativa-m10-memory-boundary-evidence`, ID `18441090528`, size `2897538` bytes, SHA-256 `423eb849c886d7c60ac097ecd11d7633a0c95ff2420cd4db9a0b0756decefaac`.
- **Task 2 exact-squash workflow:** Run `53235855456`, job `release-gates`, conclusion **success**, on the same implementation commit; elapsed time 42 minutes 29 seconds. The full release-gates step including ELF64 loader smoke and evidence upload passed. Artifact `larativa-os-0.10.5-task-2-runtime-evidence`, ID `18442033128`, size `14688139` bytes, GitHub digest `sha256:680089f639a33455d753c286013d49c1f123bd1757b5fb5400989eaf4f518e16`.
- **EFI SHA-256:** default EFI `b762853b1576cd0fce8d55222c5b98ad7f93371e2aff67116764841c3cd50109`; positive test EFI (M3 + IST) `edcf496f87675229e968b3f307bd796d1f26201aa4c8aad48c118a1481a99422`; M3 negative EFI `ed8dffd10ad92839c926d9f6344c6a7f36c3484ff0a8f49e6fcbc18bbb873c07`; IST negative EFI `b33b8a40bd922118b91d82407978cc4f626090220c0d1e5db969c158ac7606b9`.
- **Scope limitations:** PASS applies only to QEMU/OVMF. Actual Double Fault delivery was not exercised; only its TSS/IDT/stack configuration is verified. Actual stack-overflow handling is not complete. SMP/per-CPU TSS, physical hardware, Secure Boot, and DMA isolation are **NOT VERIFIED**. This acceptance does not by itself declare the complete Kernel Gate finished.

## Prototype 0.10.8 — M3 guarded-stack fault probe acceptance

- **Acceptance: PASS pada QEMU/OVMF.** Exact implementation commit: `6b94a5c5e4a81f6c4fac5e4bb3212b415c75a757`; parent baseline: `4645ffd10780c1b5648d509b75d4689f4c7f0a3f`. Dedicated workflow run #8: `53150313981`, conclusion `success`, elapsed 3 minutes 42 seconds.
- **Source checks verified on the exact implementation commit.** In `kernel/mm/diagnostics.c`, `guarded_stack_fault_probe_test()` writes `0xA5` to the first normal stack page and reads it back, then writes `0x5A` to the last normal stack page and reads it back. The normal stack remains the CPU's active kernel stack; the separate probe instructions only read the guard addresses.
- **Cleanup checks verified on the exact implementation commit.** After `larativa_guarded_stack_destroy()`, the test requires `larativa_phys_active_tag_count("guarded-stack")` to return to its pre-create count, both former guard addresses to return false from `larativa_guarded_stack_is_guard_address()`, and the stack object to have `active=false` and `mapped=false`. In `kernel/mm/guarded_stack.c`, destroy marks the matching guard record inactive; its stored low/high address fields are not zeroed. The acceptance proves the record is no longer active/classifiable, not physical erasure of those stale fields.
- **Runtime boots: PASS.** Three independent positive QEMU/OVMF boots passed; one negative CR2-mismatch boot passed by reaching the expected kernel panic path. Positive serial markers: `[PASS] M3_GUARDED_STACK_LOW_FAULT`, `HIGH_FAULT`, `RECOVERY`, `CLEANUP`, and `ACCEPTANCE`.
- **Positive fault results:** low guard CR2 `0xFFFF900000000000`, error `0`; high guard CR2 `0xFFFF900000003000`, error `0`; recovery summary `low=1 high=1 unexpected=0`.
- **Allocator/accounting:** `free_before=2101399552`, `free_after_create=2101391360`, `free_after_destroy=2101399552`, `persistent_page_table_bytes=0`. Cleanup verifies the tagged physical allocation is no longer active, both guard addresses are no longer classified as active guards, and the stack object is inactive/unmapped.
- **Negative classifier test:** expected low guard was `0xFFFF900000000000`; the probe used CR2 `0xFFFF900000000010`. Exact CR2 mismatch was rejected by the classifier and followed the existing unhandled Page Fault panic path. The negative serial log contains no `[PASS] M3_GUARDED_STACK_LOW_FAULT` or `[PASS] M3_GUARDED_STACK_ACCEPTANCE` marker.
- **EFI image SHA-256:** default EFI `f9aab5797f89945e784aaf4506aaca1f5d2c9a3200c1798e1e878b05e3c152bb`; positive test EFI `ef1849d4417d198ab74dea57753f1f5ce37a5e2bd5e0fb7455f38ce9c3fc113a`; negative test EFI `7f45b4b889efad8cdd0a41e0dd071bdf7e0fe4f24d00e3664f968bbd50c02e99`.
- **Evidence artifact:** `larativa-m10-memory-boundary-evidence`, artifact ID `18406158032`, size `1919185` bytes, SHA-256 `77f7ba4904d0322e765d234026a231c8ebd3a01331b94cb31e17e0b1d8fae6d9`.
- **Environment:** QEMU 6.2.0, machine `q35` with TCG, CPU `max`, 1 vCPU, 2048 MiB RAM; OVMF `2022.02-3ubuntu0.22.04.7`; timeout 120 seconds per boot.
- The three preceding attempts (#5–#7) failed due to runner-label and CRLF handling defects. These were runner/evidence plumbing corrections; acceptance criteria were not relaxed. The successful run #8 retained the same acceptance checks.
- **Scope and limitations:** this is a guard-page fault probe while the CPU continues using its normal kernel stack. It is **not actual stack-overflow handling**, does not verify IST, does not constitute physical-hardware evidence, and does not complete the Kernel Gate. Hardware behavior remains **NOT VERIFIED**.


## Prototype 0.10.7 — M10 ring-3 memory-boundary hardening

- Source scope: inherited PML4 effective-USER mapping audit, supervisor-only generic VMM mapping API, process-private USER mapping/protection API, effective ancestor permission calculation, and consistent ring-3 security fault events.
- Opt-in adversarial ring-3 fixtures cover kernel read/write, cross-process page read/write, port I/O, MMIO read, and WRITE pointer NULL/unmapped/overflow/cross-page cases.
- Runtime acceptance: **PASS pada QEMU/OVMF** melalui dedicated M10 run #4 (`53082238754`), workflow commit `90833f0f374bec598c9e5ff61c8b72dec217122b`; source implementasi yang diverifikasi tetap `7a422029503e41da9ec1c1f52bc562d917534651`. Checkout memverifikasi tidak ada perbedaan pada `kernel/`, `build.sh`, atau `build.ps1` dari source implementasi tersebut.
- M10 run #4: host tests dan strict static contracts PASS; default EFI dan PE memory check PASS; desktop QEMU/OVMF smoke PASS dengan screenshot 1024×768 (89 warna berbeda); adversarial EFI build PASS; seluruh ring-3 negative tests PASS: 5 Page Fault, 1 General Protection Fault, dan 4 invalid WRITE pointer yang mengembalikan `-EFAULT`. Kernel canary tidak berubah, private canary proses B bertahan, task yang melanggar dihentikan, dan scheduler/IPC tetap berjalan setelah fault.
- Evidence artifact `larativa-m10-memory-boundary-evidence` (artifact ID `18378985648`): SHA-256 upload `f63ad836df61c182e3b74fe28b29876a324cc1be42ad97fe7568d86d7dec9559`. File permission enforcement, Secure Boot, DMA/IOMMU isolation, dan hardware fisik tetap **NOT VERIFIED**; PASS hanya berlaku untuk QEMU/OVMF.

| Area | Source/host/static status | Runtime status / batas |
|---|---|---|
| UEFI/kernel entry | Clang/LLD EFI build PASS; default/first-ELF/ELF-reaper configurations compile | QEMU/OVMF tidak tersedia di workspace ini; Task 2 two-boot gate belum dijalankan di sini |
| M2–M3 descriptors/memory | GDT/TSS/IDT, allocator, VMM, mapping teardown dan guarded stack source/static PASS | Runtime memory/fault tests pending |
| M4 scheduler/IPC | 176-byte long-mode IRETQ frame; scheduler capacity 32 total slots (16 concurrent user processes maximum); source checks PASS | Task 2 run #13 M8.4 QEMU/OVMF PASS: at least 8.192 context switches, both workers ran, and IPC sender/receiver/payload matched |
| M5 ACPI/APIC/NVMe | FADT TMR_VAL_EXT width decode, PM timer fallback, triple sample, wrap-aware arithmetic, one-second normal boot and 15-second dedicated LAPIC cross-check (up to three independent attempts), bounded NVMe waits, CID/quarantine host/static PASS | Task 2 run #13 15-second clock accuracy QEMU/OVMF **PASS** (1.500 ticks, ±5%); H1 timeout and bad-CID fault injection **PASS**. Physical NVMe hardware not tested |
| M6 filesystem | LaraFS mount/read, bounded in-place write, block RMW/flush, host image persistence PASS | Task 2 run #13 QEMU/OVMF **PASS**: same disposable NVMe image preserved LaraFS file bytes across two boots; LaraFS ELF fixture also persisted and executed via VFS on boot 2. No journal/COW or power-loss recovery |
| M7/M8.5 desktop | GOP/software rendering, service-state UI, slash glyph regression PASS | Desktop QEMU runtime pending; no GPU acceleration |
| M9 input | PS/2 IRQ1/IRQ12 via I/O APIC, event queue/wake and polling fallback source checks PASS | Task 2 run #13 H2 QEMU/OVMF **PASS**: all-route, keyboard-only and mouse-only IRQ failures still delivered F3 through polling fallback |
| M10 user mode | Prototype 0.10.7 adds inherited effective-USER mapping audit, supervisor-only generic VMM APIs, private USER map/protect APIs, effective U/S/RW/NX calculation and `[SECURITY]` fault/denial events; existing ring-3/ELF foundations retained | **PASS QEMU/OVMF**, M10 run #4 `53082238754`, workflow commit `90833f0`; source `7a42202`; artifact SHA-256 `f63ad836df61c182e3b74fe28b29876a324cc1be42ad97fe7568d86d7dec9559`. Hardware/file permissions/Secure Boot/DMA NOT VERIFIED |
| M11 storage | NVMe CID/quarantine, deadline clock and CAP.TO, opt-in write/flush, bounded LaraFS writes | Task 2 run #13 H1 timeout and bad-CID QEMU fault-injection variants **PASS**; disposable-disk LaraFS persistence tests PASS. No journal/crash recovery; physical hardware remains unverified |
| M12 USB | HID boot parser, software xHCI transfer ring, desktop event adapter host tests PASS | No xHCI controller bring-up, enumeration, event ring, IRQ or hotplug |
| M13 network | DHCP/DNS parsers and limited TCP state host tests PASS | No NIC RX/TX driver, full TCP, TLS or HTTPS |
| M14+ DMA/audio | DMA allocator, IOMMU fail-closed and AC'97 BDL host/static PASS | No IOMMU domain support, audio streaming, Wi-Fi driver or GPU acceleration |

## Prototype 0.10.5 — Task 2 implementation and runtime acceptance

- `larativa_process_spawn_elf_from_vfs()` limits file size to 1 MiB, validates regular-file metadata, reads the entire file before parsing, and rechecks inode/size after the read.
- Short/truncated reads and VFS failures fail closed; the temporary kernel buffer is released through a shared cleanup path.
- Host regressions pass for valid, missing, truncated, oversized, non-ELF, directory, I/O-error, inode-replacement, allocation-failure and invalid-path inputs.
- **Single approved source correction:** commit `5ce9a323ebd1751cf40a3ad4fcf1064795a18837` (parent `c3572691b809226b5cdea7ad4dfd93b6e00254db`) changes only `kernel/arch/x86_64/clock_validation_contract.h`, increasing `LARATIVA_CLOCK_VALIDATION_MAX_SPINS` from `100000000ULL` to `300000000ULL`. No target ticks, 100 Hz expectation, ±5% tolerance, 20,000,000 µs monotonic deadline, three-attempt maximum, QEMU session timeout, workflow, checker or acceptance criterion changed.
- **Exact-commit runtime result: PASS.** Task 2 run #13 (`53087530505`), job `164391280432`, checked out source commit `5ce9a323ebd1751cf40a3ad4fcf1064795a18837`; the complete `Run full release gates including ELF64 loader smoke` step and overall workflow concluded SUCCESS.
- **15-second clock accuracy evidence:** ACPI PM timer 24-bit at port `0x608`, nominal 3,579,545 Hz; PIT channel-2 LAPIC calibration PASS at target ~100 Hz. Attempt `1/3` recorded `elapsed_us=15022086`, `lapic_ticks=1500`, `expected_us=15000000`, `spins=153092951`, `result=PASS`. The elapsed-time deviation is about 0.14724%, within ±5%. The serial log contains `[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.`; no retry was required.
- **Downstream QEMU/OVMF gates: PASS.** M8.4 completed at least 8,192 context switches with both workers and the expected IPC sender/receiver/payload; M10 ring-3 variants 1/2/3 passed; the normal process reaper returned memory to the post-warm-up baseline after 1,000 create/exit cycles; H1 timeout and bad-CID variants quarantined NVMe and revoked PCI bus mastering; H2 all-route, keyboard-only and mouse-only IRQ-failure variants delivered F3 through polling fallback.
- **Filesystem and ELF runtime gates: PASS.** LaraFS file bytes survived a second QEMU/OVMF boot on the same disposable disk. The static PIC ELF64 loader smoke passed RX/RW mappings, multi-page BSS, ring-3 syscall and exit. The LaraFS ELF fixture persisted across two boots, was loaded from VFS and executed in ring 3 on boot 2, and the disk remained byte-identical after boot 2. Three consecutive ELF reaper QEMU runs each passed 1,000 multi-page create/exit/reap cycles and returned free physical memory to baseline.
- Environment: GitHub Actions Ubuntu 22.04, QEMU 6.2.0, OVMF `2022.02-3ubuntu0.22.04.7`, Clang/LLD 17.0.6. Evidence artifact `larativa-os-0.10.5-task-2-runtime-evidence`, artifact ID `18382551461`, size 14,359,080 bytes, SHA-256 `13b832b08b8979520b66a2791a97c09c431730f0bfbca3712edb5f2a62cf3736`.
- All required Task 2 gates in run #13 completed; no downstream Task 2 gate was NOT RUN. This acceptance is QEMU/OVMF only and does not establish physical-hardware, Secure Boot, IOMMU/DMA isolation, or power-loss-recovery behavior.

## Inherited 0.10.1 — ELF first-process and reaper fixes

- `larativa_process_spawn_elf()` parses the image, creates a VMM address space, marks root ownership, and only then reads the user-region base selected by `larativa_vmm_space_create()`. This removes the failure when ELF is the first user address space.
- Spawn failure logs identify argument/NX, process ownership capacity, parser, root creation/PML4 selection, user-region, PT_LOAD page allocation/mapping/copy, stack mapping, scheduler task capacity, and rollback failures.
- Scheduler task capacity is 32 slots. VMM user-space roots and process ownership records remain bounded at 16; this is not unlimited process capacity.
- `LARATIVA_ELF_LOADER_FIRST=1` compiles a QEMU gate that intentionally skips demo ring-3 processes, then requires the first ELF load and user-mode PASS marker.
- `LARATIVA_PROCESS_REAPER_ELF_STRESS=1` adds an RX + two-page RW/BSS static PIC ELF. In 0.10.3 the stress worker first drains all boot-created process ownership records and pre-stress scheduler task resources, then warms up, captures baseline only after warm-up reap, and runs 1,000 create/exit/reap cycles. Each child checks initialized RW data, zeroed BSS, BSS writes/readbacks, and state across syscall yield; the runner rejects per-child fault markers.

## Workspace verification

- `bash tests/run_host_tests.sh`: PASS, including the generated multi-page ELF reaper fixture and first-process source contracts.
- `bash tools/validate.sh`: combined invocation exceeded the workspace command limit before returning; focused source/static checks and `bash tests/run_host_tests.sh` completed PASS when run independently.
- `clang --analyze` for the changed `kernel/arch/x86_64/apic.c`: PASS. Full `bash tools/analyze_m9_m14.sh` was attempted but timed out after five translation units; aggregate result is INCOMPLETE.
- `bash build.sh`: default EFI build PASS. Also compiled the first-user-process ELF smoke build and the combined ELF-reaper stress build.
- `python3 tools/check_build_source_parity.py`: 48/48 C/ASM source paths match between Linux and Windows build scripts. This is source-list parity, not proof of PowerShell execution.
- `bash tools/run_elf64_loader_qemu.sh`: attempted; exits 2 because `qemu-system-x86_64` is not installed. This runner now builds the ELF as the first user process.
- `bash tools/run_elf_reaper_stress_qemu.sh`: attempted; exits 2 because `qemu-system-x86_64` is not installed. The 1,000-cycle ELF runtime gate with corrected boot-process drain and per-child RW/BSS checks is not verified here.
- The local interactive workspace still does not provide QEMU/OVMF, `/dev/kvm`, or PowerShell. GitHub Actions has nevertheless executed the exact-commit Task 2 rerun and the dedicated M10 QEMU/OVMF acceptance; see the recorded outcomes above.

## Runtime acceptance required next

Task 2 release acceptance is complete: exact-source run #13 (`53087530505`, source commit `5ce9a323ebd1751cf40a3ad4fcf1064795a18837`) passed the 15-second clock gate and all downstream release gates, including H1/H2, LaraFS persistence, ELF64 loading, LaraFS-to-VFS ELF execution and three consecutive 1,000-cycle ELF reaper runs. Preserve the QEMU/OVMF-only scope of that PASS. The Kernel Gate implementation has not started.

NVMe write tests must use disposable virtual disks only. LaraFS v1 has no journal/COW, metadata transactions or power-loss recovery; clean two-boot persistence does not prove crash consistency. Hardware, SMP, IOMMU hardware mapping, power-failure recovery, and Windows PowerShell execution remain untested.

## Inherited Prototype 0.10.3 — Complete boot-task drain before ELF reaper baseline

- Wait for all boot-created ownership records to clear.
- Wait for each pre-stress user/dead/reaping scheduler task to be fully reaped and its slot to return to `TASK_UNUSED`.
- Only then create/reap warm-up and capture the free-page baseline.
- Runner requires the scheduler-resource-drain marker.
- The rest of the 1,000-cycle ELF fixture behavior is unchanged from 0.10.2.

## Prototype 0.10.2 — Reaper baseline and per-process verification

- Reaper stress waits for every boot-created user process ownership record to be cleared before warm-up; it then verifies the warm-up record is cleared before sampling free-page baseline.
- The drain has a tick deadline and yield watchdog. Failure is explicit.
- Each stress ELF checks initialized RW bytes, zeroed BSS on both pages, writes/readbacks, and persistence across a syscall yield before exiting. The QEMU runner rejects the per-process `[ELF-REAPER-FAIL]` marker.
- Concurrent user-process capacity is intentionally 16 (process ownership records and VMM roots). The scheduler has 32 total task slots, including kernel/desktop tasks.
- Runtime QEMU/OVMF must be rerun on the exact final commit; no runtime PASS is claimed from this workspace.


## Prototype 0.10.4 — Clock validation retries for Task 1

- The normal one-second clock/LAPIC comparison is performed in up to three independent attempts.
- A failed sample is logged with attempt ordinal, source, elapsed time, LAPIC tick count, expected time, spin count, result, and reason.
- NVMe remains eligible only after one attempt passes; it remains disabled if all three attempts fail.
- Every attempt retains both the monotonic deadline and hard spin-count watchdog.
- This release changes Task 1 clock-gate behavior only; Task 2 and later tasks remain unstarted.
- Local workspace QEMU/OVMF runtime is NOT RUN; three consecutive QEMU stress passes remain required.
