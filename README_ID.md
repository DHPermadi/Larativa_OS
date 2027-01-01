# LARATIVA OS — Prototype 0.10.7 (M10 Ring-3 Memory Boundary Hardening)
Prototype 0.10.7 memperketat boundary memori kernel/aplikasi ring-3: inherited effective-USER page-table mappings diaudit sebelum root proses diterbitkan; global VMM mapping API menjadi supervisor-only; USER mapping hanya lewat API address-space proses di PML4 slot privat; effective U/S, RW, dan NX dihitung dari seluruh level page-table; serta denial/fault aplikasi dicatat dengan marker `[SECURITY]`. Negative-test fixtures hanya masuk build ketika `LARATIVA_MEMORY_BOUNDARY_TEST=1`; EFI normal tidak menyertakannya. File permission, capability filesystem, IPC syscall, pemisahan GUI, Secure Boot, IOMMU/DMA isolation, dan hardware security tidak termasuk rilis ini. QEMU/OVMF acceptance dan hardware acceptance harus dinilai terpisah.


Rilis 0.10.6 adalah pemeliharaan tooling untuk Task 2 yang diperkenalkan pada 0.10.5. Kernel tetap memuat ELF64 static PIC dari file VFS di LaraFS dengan batas file 1 MiB, pembacaan penuh sebelum parsing, validasi inode/ukuran, dan cleanup buffer sementara. Perubahan 0.10.6 tidak menambahkan fitur kernel atau memulai Task 3.

**Status Task 2:** pengguna melaporkan hasil Claude PASS pada gate QEMU dua boot dengan EFI paket persis SHA-256 `246cdf3dfc79a88498e62d7657ef127407dce74e845720dd6c197d658b199196`. Boot pertama mempersistenkan fixture dan boot kedua memuatnya melalui VFS hingga ring-3 PASS. Itu adalah bukti eksternal yang diberikan pengguna, bukan hasil yang direproduksi oleh workspace ini. Commit tooling 0.10.6 menambahkan opsi EFI pra-bangun, tiga hash snapshot disk, dan sidecar SHA-256 ZIP; QEMU/OVMF tidak tersedia di workspace ini sehingga runtime 0.10.6 sendiri berstatus NOT RUN.

Task 1 sebelumnya dilaporkan oleh pengguna lulus tiga boot QEMU berturut-turut pada commit `a00aaa3c7010eb8a0800d9982d31d5e41f8c5463`; bundle repo yang digunakan untuk pengembangan 0.10.5 diverifikasi memiliki HEAD yang sama. Laporan tersebut adalah bukti eksternal yang diberikan pengguna, bukan hasil re-run pada workspace ini.

## Perubahan utama 0.10.5

- **Bounded VFS ELF load:** `larativa_process_spawn_elf_from_vfs()` menolak file kosong/lebih besar 1 MiB, memverifikasi file regular, membaca seluruh file sebelum parse, memeriksa short read, serta memvalidasi ulang inode dan ukuran.
- **Temporary buffer cleanup:** halaman sementara dilepas pada semua jalur setelah percobaan spawn; kegagalan free menghasilkan marker fault eksplisit.
- **Negative host tests:** missing, truncated, oversized, non-ELF, directory, I/O error, inode replacement, allocation failure, dan invalid path.
- **Two-boot persistence gate:** boot pertama menulis, flush, dan readback fixture ke extent LaraFS yang sebelumnya kosong; boot kedua menggunakan disk yang sama, memuat file melalui VFS, lalu menuntut marker eksekusi ring-3.
- **Runtime status saat paket 0.10.5 dibuat:** QEMU two-boot gate belum tersedia di workspace. Pengguna kemudian melaporkan Claude PASS pada EFI paket persis; lihat status Task 2 di bagian atas, yang mencatatnya sebagai bukti eksternal.

---

## Historical baseline: Prototype 0.10.4 (Clock Gate Retry for ELF Reaper Task 1)

LARATIVA OS adalah prototipe sistem operasi desktop x86-64 independen berbasis UEFI. Rilis 0.10.4 memperkuat clock trust gate untuk Task 1 ELF reaper stress: baseline menunggu ownership record proses dan task scheduler boot yang masih memiliki resource sampai proses reaper menyelesaikan seluruh cleanup. Fixture ELF reaper kini memvalidasi initialized RW data, zeroed BSS pada kedua halaman, penulisan BSS, dan preservasi setelah syscall yield pada setiap siklus. Clock gate normal tetap sekitar satu detik per percobaan; satu jendela pengukuran yang meleset dapat dicoba ulang hingga tiga percobaan independen. Tiap percobaan dicatat ke serial log dan setiap percobaan tetap dibatasi deadline serta spin watchdog. Jika ketiganya gagal, clock ditandai tidak tepercaya dan NVMe tetap dinonaktifkan; satu hasil retry tidak pernah melonggarkan toleransi ±5%.

**Status rilis:** clean build, host tests, clock/reaper/source validators, build-source parity, dan targeted Clang Static Analyzer untuk `apic.c` lulus pada workspace ini. Agregat analyzer 19 translation units belum selesai karena timeout workspace. QEMU/OVMF tidak tersedia di workspace ini, sehingga boot/runtime acceptance dan eksekusi ELF loader dan tiga kali stress reaper runtime 0.10.4 masih pending. Jangan menyamakan source/host/static PASS dengan runtime PASS.

### Perubahan 0.10.4

- **Clock gate retries:** normal boot runs up to three independent 100-tick comparisons against the calibrated LAPIC. A transient out-of-tolerance sample is logged as `RETRY`; NVMe is disabled only after the third failed attempt.
- **Per-attempt diagnostics:** each window logs attempt number, clock source, elapsed microseconds, LAPIC ticks, expected microseconds, spin count, result, and failure reason.
- **Fail-closed remains:** every attempt has its own monotonic deadline and hard spin ceiling. A missing/stopped clock or a persistently inaccurate source still disables NVMe after three attempts.
- **Task 1 only:** no later task in the user's ten-task queue is included. Runtime acceptance still requires three successful QEMU+OVMF stress runs on the exact commit and EFI.


- **Complete boot-process drain:** sebelum warm-up dan baseline, stress worker menunggu ownership record kosong serta semua user/dead/reaping task yang dibuat sebelum stress task telah benar-benar kembali ke `TASK_UNUSED` setelah stack dan address space dibebaskan. Batas tick dan yield watchdog tetap aktif.
- **Exact boot-task boundary:** task ID stress saat ini menjadi batas eksklusif; semua proses boot dibuat lebih awal di `kernel.c`, sehingga masuk ke pemeriksaan drain.
- **Runtime acceptance:** runner wajib melihat marker drain scheduler, marker baseline pasca-warm-up, dan hasil 1.000 siklus. Tugas lain tidak termasuk perubahan rilis ini.

## Riwayat fitur 0.10.2

- **Reliable reaper baseline:** semua ownership record proses yang dibuat selama boot harus menjadi kosong sebelum warm-up. Drain memiliki batas 2.000 scheduler ticks dan yield watchdog, serta menghasilkan log jumlah record awal. Baseline baru diambil setelah warm-up ikut direap dan tidak tersisa ownership record.
- **Per-process ELF verification:** setiap stress ELF membaca initialized RW data, memeriksa zeroed BSS di awal dan akhir dua halaman, menulis/membaca sentinel pada kedua halaman, melakukan syscall yield, lalu memverifikasi data sekali lagi sebelum exit. Kegagalan menulis `[ELF-REAPER-FAIL]` dan membuat gate gagal.
- **Concurrent process capacity:** maksimum 16 proses user yang memiliki address space secara bersamaan. Batas ini disengaja dan selaras dengan 16 process ownership records serta 16 VMM user-space roots. Scheduler memiliki 32 task slots yang juga dipakai task kernel/desktop; 32 bukan batas proses user. Stress 1.000 siklus tetap dilakukan satu proses ELF pada satu waktu. Kapasitas simultan 16 proses didokumentasikan dan diperiksa secara statis; uji saturasi 16 proses bersamaan di QEMU belum dilakukan.

## Perubahan yang diwarisi 0.10.1

- **First ELF process:** `larativa_process_spawn_elf()` kini memanggil `larativa_vmm_space_create()` dan menetapkan `root_created` sebelum meminta `larativa_vmm_user_region_base()`. Gate khusus melewati demo ring-3 agar ELF menjadi address space user pertama.
- **Spawn diagnostics:** setiap tahap loader melaporkan alasan gagal yang berbeda (argumen/NX/record penuh/parser/address space/user region/PT_LOAD/stack/task capacity/rollback).
- **Scheduler capacity:** kapasitas task dinaikkan dari 8 menjadi 32 slot. Batas maksimum proses user bersamaan tetap 16, sesuai kapasitas VMM dan process record; 32 task slot scheduler juga dipakai task kernel/desktop.
- **ELF reaper fixture:** ditambahkan ELF64 static PIC tanpa output yang berakhir melalui syscall exit, dengan RX dan RW/BSS dua halaman. Stress gate melakukan warm-up, 1.000 create/exit/reap, lalu mewajibkan free physical bytes kembali ke baseline.
- **Runtime gates:** `run_elf64_loader_qemu.sh` sekarang menguji ELF sebagai proses ring-3 pertama. `run_elf_reaper_stress_qemu.sh` menguji 1.000 ELF multi-page setelah drain semua proses boot, warm-up reap, dan per-proses RW/BSS/yield validation; keduanya diwajibkan oleh release orchestrator dan CI.
- **Build options:** `LARATIVA_ELF_LOADER_FIRST=1` memerlukan `LARATIVA_ELF_LOADER_SMOKE=1`; `LARATIVA_PROCESS_REAPER_ELF_STRESS=1` memerlukan `LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1`. Linux dan Windows scripts memakai flag yang sama.


### Fondasi yang diwarisi dari 0.10.0

- **Clock policy:** calibrated invariant TSC tetap diprioritaskan. Jika tidak tersedia atau kalibrasinya gagal, kernel membaca ACPI FADT `PM_TMR_BLK` atau `X_PM_TMR_BLK` GAS pada System-I/O, lebar 24/32-bit. PM timer berjalan pada 3.579545 MHz; wrap counter diakumulasikan pada pembacaan clock dan APIC periodic timer interrupt. Jika tidak ada sumber clock yang valid, NVMe tetap fail-closed dan log menjelaskan alasan.
- **FADT safety:** parser memeriksa panjang tabel, alamat port, address space GAS, bit offset dan akses register 32-bit; resolusi counter tetap ditentukan oleh flag FADT TMR_VAL_EXT. Fallback ini adalah ACPI PM timer; HPET belum diimplementasikan.
- **Clock gate:** FADT `TMR_VAL_EXT` menentukan counter 24/32-bit; boot normal membandingkan clock terhadap 100 calibrated 100 Hz LAPIC ticks (~1 detik), sedangkan QEMU clock-accuracy suite menggunakan 1.500 ticks (~15 detik). Keduanya memiliki deadline dan spin watchdog.
- **NVMe timeout:** controller-ready and command waits use monotonic deadlines plus independent hard poll ceilings.
- **Reaper stress:** mode `LARATIVA_REAPER_STRESS_FAST=1` hanya untuk test build with `LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1`; proses anak melakukan satu yield lalu exit. Demo normal tidak berubah dan tetap menjalankan 16 yield. Runner sekarang default 600 detik (`PROCESS_REAPER_RUN_SECONDS` dapat mengubahnya), dan tetap mewajibkan 1.000 create/exit serta free-page baseline kembali sama.
- **Diagnostics:** newline literal yang sebelumnya tercetak sebagai `\n` sudah diperbaiki menjadi baris log sebenarnya.
- **Toolchain identity:** `build.sh` dan `build.ps1` menghasilkan `build/TOOLCHAIN.txt` berisi versi Clang/LLD, target, `/Brepro`, demo variant, dan stress flag. `/Brepro` menjaga reproducibility dengan input dan versi toolchain yang sama; hash lintas versi compiler/linker tidak dijamin sama.
- **ELF64 loader:** hanya static PIC `ET_DYN` x86-64. `ET_EXEC`, PT_DYNAMIC, PT_INTERP, relocation sections, TLS, dan executable stack ditolak. Loader bukan dynamic linker dan belum kompatibel dengan binary Linux umum.
- **CI:** `.github/workflows/larativa-0-10-5-runtime.yml` memasang QEMU/OVMF dan menjalankan seluruh runtime release gate termasuk ELF smoke pada push, pull request, atau manual dispatch. Workflow memverifikasi Clang dan LLD upstream versi 17.0.6, lalu menjalankan release gate penuh. Workflow belum dijalankan karena repository belum dipush/trigger pada remote GitHub.

## Fitur dan batas implementasi

| Area | Fondasi yang tersedia | Belum dianggap selesai |
|---|---|---|
| M9 input | PS/2 IRQ1/IRQ12 melalui I/O APIC, antrean event, desktop wake, polling fallback | USB HID controller runtime dan hardware input acceptance |
| M10 user mode | Dua demo ring 3, CR3/TSS switching, syscall, pointer validation, process ownership/reaper, static PIC ET_DYN loader, 1.000-cycle sequential multi-page ELF reaper fixture | Exact ELF QEMU execution, concurrent-child stress, fault-terminated ELF stress, mid-load failure injection, ELF relocations and dynamic linking |
| M11 storage | NVMe CID/quarantine, monotonic deadline + CAP.TO, opt-in write/flush, bounded LaraFS in-place write | Journal/COW, metadata transactions, crash/power-loss recovery dan 2-boot QEMU acceptance 0.9.4 |
| M12 USB | HID boot report parser, software xHCI transfer ring | xHCI controller initialization, enumeration, descriptors, event ring dan hotplug |
| M13 network | DHCP/DNS parser, limited TCP state core | NIC RX/TX, full TCP data plane, TLS/HTTPS |
| M14+ hardware | DMA allocator, IOMMU fail-closed, AC'97 BDL helper | IOMMU domains, audio streaming DMA, Wi-Fi chipset/firmware dan GPU acceleration |

## Validasi di workspace ini

`bash build.sh`, `bash tests/run_host_tests.sh`, targeted `clang --analyze kernel/arch/x86_64/apic.c`, dan semua checker source/static dijalankan. Agregat `bash tools/analyze_m9_m14.sh` sempat melaporkan lima translation units PASS, lalu timeout sebelum hasil akhir 19 unit. `tools/validate.sh` juga mencapai batas waktu dalam invokasi gabungan; host suite yang dijalankan terpisah selesai PASS. Host tests mencakup malformed ELF64, valid ELF smoke/reaper fixtures, first-process ordering contracts, process-spawn diagnostics, scheduler capacity, synthetic ACPI FADT, PM timer 24/32-bit arithmetic, LaraFS host persistence, NVMe deadline contracts, dan M9–M14 parser/structure tests. Validator gabungan pernah mencapai timeout ketika analyzer dijalankan setelah host tests; log status memisahkan hasil per kelompok.

`build/TOOLCHAIN.txt` mencatat Clang 17.0.0 dan LLD 17.0.0 untuk build ini. Dua clean build Linux dengan toolchain/input sama harus menghasilkan EFI hash yang sama setelah `/Brepro`. Ini tidak menyatakan hash dari toolchain lain akan identik. Windows PowerShell build belum dijalankan di workspace ini.

QEMU dan OVMF tidak terpasang. Karena itu boot baseline, clock accuracy runtime, ring 3, reaper 1.000 siklus dengan drain baseline baru, H1 timeout/bad-CID, H2 route-failure fallback, LaraFS NVMe two-boot readback, dan ELF ring-3 smoke **belum dijalankan di sini**. CI disiapkan, tetapi belum ada hasil workflow dari GitHub.

## Build dan tes

Linux:

```bash
bash build.sh
bash tools/validate.sh
bash tools/validate_release_0_10.sh  # requires QEMU + OVMF; full runtime gate including ELF smoke
```

Host tests:

```bash
bash tests/run_host_tests.sh
```

Windows PowerShell (LLVM Clang + LLD):

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## Kebijakan storage dan release

- NVMe/block write tetap **disabled by default**. Hanya explicit test build yang mengaktifkan write pada disposable virtual disk. Jangan gunakan disk host/produksi.
- LARAFS v1 belum memiliki journal/COW, metadata transactions atau power-loss recovery. Two-boot clean write/flush/readback bukan bukti crash consistency.
- IOMMU-present systems tetap fail-closed sampai domain/mapping IOMMU benar-benar tersedia.
- ELF loader saat ini menerima hanya static PIC `ET_DYN` dengan tanpa relocations/dynamic linking; jangan menganggapnya ELF loader umum. Jalankan ELF smoke QEMU sebelum memperluasnya.
- Status milestone harus didukung oleh source commit, versi toolchain, SHA-256 EFI, konfigurasi QEMU/OVMF, serial log dan output gate. Static/host PASS tidak pernah menggantikan runtime PASS.

## Riwayat

Riwayat milestone 0.8.5 sampai 0.10.6 dipelihara pada satu file [`CHANGELOG.md`](CHANGELOG.md). Detail state dan acceptance ada pada [`docs/STATUS.md`](docs/STATUS.md), [`docs/ROADMAP.md`](docs/ROADMAP.md), dan [`docs/RELEASE_0_10_5.md`](docs/RELEASE_0_10_5.md), serta [`docs/ELF64_STATIC_PIC_LOADER.md`](docs/ELF64_STATIC_PIC_LOADER.md).


## Uji dua boot dengan EFI paket persis dan checksum ZIP (0.10.6)

Untuk menguji EFI yang sudah dibangun/diekspor tanpa membangun ulang:

```bash
LARAFS_ELF_REBOOT_EFI=/path/to/BOOTX64_LARAFS_ELF_VFS.EFI \
  bash tools/run_larafs_elf_reboot_qemu.sh
```

Nama `ELF_REAPER_EFI` juga diterima sebagai alias kompatibilitas. Saat variabel EFI diisi, runner menyalin image persis itu ke media boot; runner hanya membuat fixture data untuk disk dan tidak menjalankan `build.sh`. Output serta `build/qemu_larafs_elf_reboot/` menyimpan SHA-256 disk sebelum boot pertama, di antara boot, dan setelah boot kedua. Gate menuntut hash setelah boot 1 dan boot 2 sama serta isi disk tidak berubah di luar extent fixture.

Buat file checksum untuk satu atau beberapa ZIP ekspor:

```bash
bash tools/write_zip_sha256.sh dist/*.zip
(cd dist && sha256sum -c NAMA_PACKAGE.zip.sha256)
```

`tools/package_release_0_10_6.sh [direktori-ekspor]` membuat source ZIP dan Git bundle, lalu menulis sidecar `.sha256` untuk setiap ZIP yang ada pada direktori ekspor. Gunakan hanya image disk virtual disposable untuk gate persistence; LaraFS v1 belum menyediakan journal/COW atau pemulihan power-loss.
