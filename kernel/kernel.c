#include "include/larativa_kernel.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/ist.h"
#include "mm/memory.h"
#include "arch/x86_64/apic.h"
#include "sched/scheduler.h"
#include "firmware/acpi.h"
#include "bus/pci/pci.h"
#include "arch/x86_64/ioapic.h"
#include "drivers/storage/nvme.h"
#include "diagnostics/hardware.h"
#include "services/service.h"
#include "storage/block.h"
#include "fs/larafs.h"
#include "gui/desktop.h"
#include "gui/input.h"
#include "net/net.h"
#include "audio/audio.h"
#include "display/gpu.h"
#include "browser/browser.h"
#include "process/process.h"
#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_TEST
#include "mm/actual_stack_overflow_test.h"
#endif
#ifdef LARATIVA_MEMORY_BOUNDARY_TEST
#include "process/memory_boundary_tests.h"
#endif
#ifdef LARATIVA_ROOM_ISOLATION_TEST
#include "process/room_isolation_tests.h"
#endif
#ifdef LARATIVA_LARAFS_ELF_REBOOT_TEST
#include "process/elf_vfs.h"
#endif
#ifdef LARATIVA_ELF_LOADER_SMOKE
#include "process/elf_smoke_image.h"
#endif

#define EFI_MEMORY_DESCRIPTOR_MIN_SIZE 40u
#define EFI_CONVENTIONAL_MEMORY 7u
#define EFI_PAGE_SIZE 4096u

typedef struct LARATIVA_PACKED {
    uint32_t type;
    uint32_t padding;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t number_of_pages;
    uint64_t attribute;
} larativa_efi_memory_descriptor_t;


#ifdef LARATIVA_LARAFS_ELF_REBOOT_TEST
static bool g_larafs_elf_ready_after_reboot;

static bool larafs_elf_fixture_matches_disk(void) {
    larativa_fs_dirent_t entry;
    uint8_t chunk[512];
    uint64_t offset = 0;
    if (!larativa_larafs_stat("/BIN/ELFSMOKE.ELF", &entry) ||
        entry.type != LARATIVA_FS_NODE_FILE || entry.size != larativa_elf_smoke_image_size)
        return false;
    while (offset < larativa_elf_smoke_image_size) {
        uint64_t request = larativa_elf_smoke_image_size - offset;
        uint64_t read_count = 0;
        if (request > sizeof(chunk)) request = sizeof(chunk);
        if (!larativa_larafs_read("/BIN/ELFSMOKE.ELF", offset, chunk, request, &read_count) ||
            read_count != request) return false;
        for (uint64_t i = 0; i < request; ++i)
            if (chunk[i] != larativa_elf_smoke_image[offset + i]) return false;
        offset += request;
    }
    return true;
}

static void run_larafs_elf_reboot_test(void) {
    if (!larativa_larafs_is_mounted() || !larativa_block_is_available()) {
        larativa_serial_write("[FAIL] LARAFS ELF reboot gate requires the disposable NVMe test image.\n");
        return;
    }
    if (larafs_elf_fixture_matches_disk()) {
        g_larafs_elf_ready_after_reboot = true;
        (void)larativa_block_set_write_enabled(false);
        larativa_serial_write("[TEST] LARAFS ELF fixture survived a separate UEFI boot; next stage will load it through VFS.\n");
        return;
    }

    larativa_serial_write("[TEST] LARAFS ELF fixture absent or not yet committed; writing first-boot image.\n");
    bool write_enabled = larativa_block_set_write_enabled(true);
    uint64_t written = 0;
    bool wrote = write_enabled && larativa_larafs_write("/BIN/ELFSMOKE.ELF", 0,
        larativa_elf_smoke_image, larativa_elf_smoke_image_size, &written) &&
        written == larativa_elf_smoke_image_size;
    bool flushed = wrote && larativa_block_flush();
    bool verified = flushed && larafs_elf_fixture_matches_disk();
    bool readonly_restored = write_enabled && larativa_block_set_write_enabled(false);
    if (verified && readonly_restored) {
        larativa_serial_write("[TEST] LARAFS ELF fixture written, flushed and read back; reboot VM with the same disposable disk.\n");
    } else {
        larativa_serial_write("[FAIL] LARAFS ELF first-boot write/flush/readback failed.\n");
    }
}
#endif

#ifdef LARATIVA_LARAFS_REBOOT_TEST
static const char g_larafs_persist_marker[] = "LARATIVA_PERSIST_V092\n";

static bool bytes_equal(const uint8_t *a, const uint8_t *b, uint64_t length) {
    if (!a || !b) return false;
    for (uint64_t i = 0; i < length; ++i) if (a[i] != b[i]) return false;
    return true;
}

static void run_larafs_reboot_persistence_test(void) {
    const uint64_t marker_length = sizeof(g_larafs_persist_marker) - 1u;
    uint8_t current[sizeof(g_larafs_persist_marker)] = {0};
    uint64_t read_count = 0;
    if (!larativa_larafs_is_mounted() || !larativa_block_is_available()) {
        larativa_serial_write("[FAIL] LARAFS reboot persistence test requires a mounted disposable NVMe image.\n");
        return;
    }
    if (!larativa_block_set_write_enabled(true)) {
        larativa_serial_write("[FAIL] LARAFS reboot persistence test could not opt in to disposable-image writes.\n");
        return;
    }
    if (larativa_larafs_read("/README.txt", 0, current, marker_length, &read_count) &&
        read_count == marker_length &&
        bytes_equal(current, (const uint8_t *)g_larafs_persist_marker, marker_length)) {
        (void)larativa_block_set_write_enabled(false);
        larativa_serial_write("[PASS] LARAFS reboot persistence marker read back after a separate UEFI boot.\n");
        return;
    }

    uint64_t written = 0;
    bool wrote = larativa_larafs_write("/README.txt", 0, g_larafs_persist_marker,
                                       marker_length, &written) && written == marker_length;
    bool flushed = wrote && larativa_block_flush();
    read_count = 0;
    bool readback = flushed && larativa_larafs_read("/README.txt", 0, current,
        marker_length, &read_count) && read_count == marker_length &&
        bytes_equal(current, (const uint8_t *)g_larafs_persist_marker, marker_length);
    bool readonly_restored = larativa_block_set_write_enabled(false);
    if (readback && readonly_restored) {
        larativa_serial_write("[TEST] LARAFS persistence phase 1 written, flushed and read back; reboot VM with the same disposable disk.\n");
    } else {
        larativa_serial_write("[FAIL] LARAFS persistence phase 1 write/flush/readback failed.\n");
    }
}
#endif

static void report_memory_map(void *memory_map,
                              uint64_t map_size,
                              uint64_t descriptor_size,
                              uint32_t descriptor_version) {
    uint64_t entries = 0;
    uint64_t conventional_bytes = 0;

    if (memory_map && descriptor_size >= EFI_MEMORY_DESCRIPTOR_MIN_SIZE && descriptor_size != 0) {
        entries = map_size / descriptor_size;
        const uint8_t *cursor = (const uint8_t *)memory_map;
        for (uint64_t i = 0; i < entries; ++i) {
            const larativa_efi_memory_descriptor_t *descriptor =
                (const larativa_efi_memory_descriptor_t *)(cursor + (i * descriptor_size));
            if (descriptor->type == EFI_CONVENTIONAL_MEMORY) {
                conventional_bytes += descriptor->number_of_pages * EFI_PAGE_SIZE;
            }
        }
    }

    larativa_serial_write("[BOOT] UEFI memory-map entries: ");
    larativa_serial_write_u64(entries);
    larativa_serial_write("\n[BOOT] Conventional memory reported (bytes): ");
    larativa_serial_write_u64(conventional_bytes);
    larativa_serial_write("\n[BOOT] Descriptor version: ");
    larativa_serial_write_u64(descriptor_version);
    larativa_serial_write("\n");
}

LARATIVA_NORETURN void larativa_kernel_main(void *memory_map,
                                             uint64_t map_size,
                                             uint64_t descriptor_size,
                                             uint32_t descriptor_version,
                                             void *image_base,
                                             uint64_t image_size,
                                             void *acpi_rsdp,
                                             uint64_t framebuffer_base,
                                             uint64_t framebuffer_size,
                                             uint32_t framebuffer_width,
                                             uint32_t framebuffer_height,
                                             uint32_t pixels_per_scanline,
                                             uint32_t pixel_format) {
    larativa_cli();
    larativa_serial_init();
    larativa_serial_write("\n==============================================\n");
    larativa_serial_write(" LARATIVA OS | PROTOTYPE 0.10.11\n");
    larativa_serial_write(" Independent x86-64 kernel bring-up\n");
    larativa_serial_write("==============================================\n");

    report_memory_map(memory_map, map_size, descriptor_size, descriptor_version);

    larativa_serial_write("[CORE] Installing Global Descriptor Table...\n");
    larativa_gdt_init();
    larativa_serial_write("[OK] GDT loaded; kernel segments reloaded; TSS active.\n");

    larativa_serial_write("[CORE] Installing 256-entry Interrupt Descriptor Table...\n");
    larativa_idt_init();
    larativa_serial_write("[OK] IDT loaded; exception and interrupt stubs installed.\n");

    larativa_serial_write("[CORE] Remapping legacy PIC and masking all hardware IRQs...\n");
    larativa_pic_init_masked();
    larativa_serial_write("[OK] PIC remapped to vectors 32..47; all IRQ lines masked.\n");

    larativa_serial_write("[TEST] Triggering controlled software interrupt INT 0x80...\n");
    __asm__ __volatile__("int $0x80" ::: "memory");
    larativa_serial_write("[PASS] IDT common entry/dispatch/IRET path returned.\n");

    larativa_serial_write("[TEST] Triggering recoverable breakpoint INT3...\n");
    __asm__ __volatile__("int3" ::: "memory");
    larativa_serial_write("[PASS] Breakpoint handler returned to interrupted instruction.\n");

    larativa_serial_write("\n[CORE] Initializing Physical Page Allocator...\n");
    if (!larativa_phys_init(memory_map, map_size, descriptor_size, descriptor_version)) {
        larativa_serial_write("[FATAL] Physical memory manager could not initialize.\n");
        larativa_cpu_halt();
    }

    larativa_serial_write("[CORE] Initializing Virtual Memory Manager and page-table walker...\n");
    if (!larativa_vmm_init()) {
        larativa_serial_write("[FATAL] Virtual memory manager could not initialize.\n");
        larativa_cpu_halt();
    }

    larativa_serial_write("[CORE] Allocating guarded DF IST1 and PF IST4 stacks...\n");
    if (!larativa_ist_foundation_init()) {
        larativa_serial_write("[FATAL] Guarded exception IST setup failed closed; scheduler will not start.\n");
        larativa_cpu_halt();
    }

    larativa_serial_write("[CORE] Protecting loaded kernel image sections...\n");
    if (!larativa_memory_protect_kernel_image(image_base, image_size)) {
        larativa_serial_write("[FATAL] Kernel image page protection failed; refusing to continue.\n");
        larativa_cpu_halt();
    }

    if (!larativa_vmm_enable_write_protect()) {
        larativa_serial_write("[FATAL] Could not safely enable supervisor write-protect.\n");
        larativa_cpu_halt();
    }

    larativa_serial_write("[CORE] Running memory subsystem self-tests...\n");
    if (!larativa_memory_self_test()) {
        larativa_serial_write("[FATAL] One or more memory subsystem self-tests failed.\n");
        larativa_memory_diagnostics_dump();
        larativa_cpu_halt();
    }
    larativa_serial_write("[PASS] Memory subsystem self-tests completed.\n");
#ifdef LARATIVA_IST_FOUNDATION_TEST
    if (!larativa_ist_foundation_test()) {
        larativa_serial_write("[FATAL] IST foundation acceptance probe failed closed.\n");
        larativa_cpu_halt();
    }
#endif
    larativa_memory_diagnostics_dump();

    larativa_serial_write("\n[READY] M2 Kernel Core + M3 Memory Management active.\n");

    larativa_serial_write("\n[CORE] Parsing ACPI RSDP, XSDT/RSDT, MADT and MCFG...\n");
    bool acpi_ready = larativa_acpi_init(acpi_rsdp);
    const larativa_acpi_info_t *acpi_info = larativa_acpi_get_info();
    if (!acpi_ready) {
        larativa_serial_write("[WARN] ACPI topology unavailable; PCI legacy fallback will be attempted.\n");
    } else if (acpi_info->has_madt && acpi_info->lapic_address != 0) {
        larativa_lapic_set_physical_base_override(acpi_info->lapic_address);
    }

    larativa_serial_write("[CORE] Enumerating PCI/PCIe functions...\n");
    if (!larativa_pci_init(acpi_info)) {
        larativa_serial_write("[WARN] PCI enumeration did not complete.\n");
    }

    larativa_serial_write("\n[CORE] Initializing Local APIC (xAPIC/x2APIC)...\n");
    if (!larativa_lapic_init()) {
        larativa_serial_write("[FATAL] Local APIC initialization failed; scheduler not started.\n");
        larativa_cpu_halt();
    }
    bool clock_calibrated = larativa_clock_calibrate();
    if (!clock_calibrated) {
        larativa_serial_write("[WARN] No usable monotonic clock source; NVMe will remain disabled.\n");
    }

    larativa_serial_write("[CORE] Initializing ACPI I/O APIC interrupt routing...\n");
    if (!larativa_ioapic_init(acpi_info)) {
        larativa_serial_write("[INFO] I/O APIC routing unavailable; legacy PIC remains masked.\n");
    }

    bool clock_validated = clock_calibrated && larativa_clock_validate_against_lapic();
    if (!clock_validated) {
        larativa_serial_write("[WARN] Monotonic clock unavailable or failed bounded LAPIC accuracy validation; NVMe will remain disabled.\n");
    }

    larativa_serial_write("[CORE] Probing NVMe storage controller (read-only interface)...\n");
    if (!larativa_nvme_init()) {
        larativa_serial_write("[WARN] NVMe controller found but initialization was not completed.\n");
    }
#if defined(LARATIVA_NVME_TEST_INJECT_TIMEOUT) || defined(LARATIVA_NVME_TEST_INJECT_BAD_CID)
    if (!larativa_nvme_fault_injection_test()) {
        larativa_serial_write("[FAIL] H1 NVMe fault-injection acceptance failed.\n");
    }
#endif

    larativa_hardware_diagnostics_dump();
    larativa_serial_write("\n[READY] M2 Kernel + M3 Memory + M4 Scheduler groundwork + M5 Device Discovery active.\n");

    larativa_serial_write("\n[CORE] Initializing M8 Ethernet/IPv4/ARP/UDP and Wi-Fi frame foundations...\n");
    if (!larativa_net_init()) larativa_serial_write("[WARN] Network protocol core initialization failed.\n");
    larativa_serial_write("[CORE] Initializing native audio mixer and legacy PC-speaker fallback...\n");
    if (!larativa_audio_init()) larativa_serial_write("[WARN] Audio core initialization failed.\n");

    larativa_serial_write("\n[CORE] Starting M6 block storage, LARAFS, tmpfs, VFS and system services...\n");
    if (!larativa_services_init()) {
        larativa_serial_write("[WARN] One or more optional services did not reach RUNNING state; core boot continues.\n");
    }
#ifdef LARATIVA_LARAFS_REBOOT_TEST
    run_larafs_reboot_persistence_test();
#endif
#ifdef LARATIVA_LARAFS_ELF_REBOOT_TEST
    run_larafs_elf_reboot_test();
#endif
    larativa_serial_write("[READY] M6 storage abstraction + filesystems + internal service manager initialized.\n");
    if (!larativa_browser_init()) larativa_serial_write("[WARN] Native browser could not initialize its local welcome page.\n");

    bool desktop_ready = false;
    larativa_video_mode_t video_mode = {
        framebuffer_base, framebuffer_size, framebuffer_width, framebuffer_height,
        pixels_per_scanline, pixel_format
    };
    larativa_gpu_init(&video_mode);
    if (framebuffer_base != 0 && framebuffer_width != 0 && framebuffer_height != 0) {
        larativa_serial_write("\n[CORE] Initializing M8 GOP software graphics, compositor, desktop and browser window...\n");
        desktop_ready = larativa_desktop_init(&video_mode);
        if (desktop_ready) larativa_serial_write("[READY] M8 native framebuffer desktop and local browser shell initialized.\n");
        else larativa_serial_write("[WARN] M8 desktop disabled: framebuffer mapping or mode validation failed.\n");
    } else {
        larativa_serial_write("[WARN] UEFI GOP unavailable; continuing with serial-only kernel mode.\n");
    }

    larativa_serial_write("\n[CORE] Preparing preemptive scheduler and kernel IPC demo tasks...\n");
    if (!larativa_scheduler_init() || !larativa_scheduler_prepare_demo_tasks()) {
        larativa_serial_write("[FATAL] Scheduler/task preparation failed.\n");
        larativa_cpu_halt();
    }
#ifdef LARATIVA_LARAFS_ELF_REBOOT_TEST
    if (g_larafs_elf_ready_after_reboot) {
        uint32_t elf_vfs_task = larativa_process_spawn_elf_from_vfs("/BIN/ELFSMOKE.ELF", "larafs-elf-vfs-smoke");
        if (elf_vfs_task == UINT32_MAX)
            larativa_serial_write("[FAIL] ELF64 file from LaraFS could not be loaded through VFS.\n");
        else
            larativa_serial_write("[TEST] Static PIC ELF64 process scheduled from LaraFS after reboot.\n");
    } else {
        larativa_serial_write("[TEST] First boot only persisted ELF fixture; execution is reserved for the next boot.\n");
    }
#else
#ifdef LARATIVA_ELF_LOADER_FIRST
    larativa_serial_write("[TEST] ELF loader first-user-process gate active; demo ring-3 tasks are skipped.\n");
#else
    if (!larativa_process_create_demo_tasks())
        larativa_serial_write("[WARN] Ring-3 process smoke tests could not be prepared; kernel remains ring-0 capable.\n");
#endif
#ifdef LARATIVA_ELF_LOADER_SMOKE
    uint32_t elf_smoke_task = larativa_process_spawn_elf(larativa_elf_smoke_image,
        larativa_elf_smoke_image_size, "elf64-loader-smoke");
    if (elf_smoke_task == UINT32_MAX)
        larativa_serial_write("[FAIL] ELF64 loader smoke process could not be prepared.\n");
    else
        larativa_serial_write("[TEST] Static PIC ELF64 RX/RW/BSS smoke process scheduled.\n");
#endif
#endif
#ifdef LARATIVA_MEMORY_BOUNDARY_TEST
    if (!larativa_vmm_boundary_self_test()) {
        larativa_serial_write("[FATAL] M10 VMM boundary self-test failed.\n");
        larativa_cpu_halt();
    }
    if (!larativa_memory_boundary_tests_prepare(framebuffer_base)) {
        larativa_serial_write("[FAIL] M10 memory-boundary test fixture preparation failed.\n");
        larativa_cpu_halt();
    }
#endif
#ifdef LARATIVA_ROOM_ISOLATION_TEST
    if (!larativa_room_isolation_tests_prepare()) {
        larativa_serial_write("[FAIL] Room isolation probe preparation failed.\n");
        larativa_cpu_halt();
    }
#endif
#ifdef LARATIVA_ENABLE_PROCESS_REAPER_STRESS
    if (larativa_scheduler_create_task("process-reaper-stress",
            larativa_process_reaper_stress_task, NULL, 8u) == UINT32_MAX) {
        larativa_serial_write("[FAIL] Process reaper stress task registration failed.\n");
    } else {
        larativa_serial_write("[TEST] 1000-cycle process reaper stress enabled.\n");
    }
#endif
    if (desktop_ready) {
        uint32_t desktop_task = larativa_scheduler_create_task("desktop-shell", larativa_desktop_task, NULL, 8u);
        if (desktop_task == UINT32_MAX)
            larativa_serial_write("[WARN] Desktop rendered but interactive task registration failed.\n");
        else
            larativa_desktop_set_task_id(desktop_task);
    }

#ifdef LARATIVA_ACTUAL_STACK_OVERFLOW_TEST
    if (!larativa_actual_stack_overflow_test_prepare()) {
        larativa_serial_write("[FATAL] Actual guarded task-stack overflow test preparation failed closed.\n");
        larativa_cpu_halt();
    }
#endif
    larativa_serial_write("[READY] APIC + periodic timer + round-robin scheduler + per-task IPC prepared.\n");
    larativa_serial_write("[INFO] Scheduler remains single-core and ring-0 only; I/O APIC entries stay masked until explicitly routed.\n");
    larativa_scheduler_start();
}

LARATIVA_NORETURN void larativa_cpu_halt(void) {
    larativa_cli();
    for (;;) larativa_hlt();
}
