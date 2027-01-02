# LARATIVA OS — Current Status (Prototype 0.10.9)

Status membedakan source/build/host/static validation dari runtime QEMU/OVMF dan hardware acceptance. Task 1 dilaporkan pengguna lulus tiga boot pada commit `a00aaa3c7010eb8a0800d9982d31d5e41f8c5463`. Task 2 sebelumnya gagal pada clock accuracy gate di run #11 attempts 1–2 dan run #12; setelah satu perubahan source yang disetujui (watchdog iterasi 100.000.000 menjadi 300.000.000), exact-commit Task 2 run #13 **PASS** pada QEMU/OVMF, termasuk clock 15 detik, H1/H2, LaraFS dua boot, ELF VFS dan tiga stress-run ELF reaper. M10 tetap merupakan acceptance terpisah dan **PASS** pada run #4.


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
