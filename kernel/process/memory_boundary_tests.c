#include "memory_boundary_tests.h"
#ifdef LARATIVA_MEMORY_BOUNDARY_TEST

#include "process.h"
#include "../mm/memory.h"
#include "../sched/scheduler.h"
#include "../include/larativa_kernel.h"

#define MB_PRIVATE_PAGE_OFFSET 0x20000ULL
#define MB_EXPECTED_PAGE_FAULTS 5ULL
#define MB_EXPECTED_GENERAL_PROTECTION 1ULL
#define MB_EXPECTED_SYSCALL_POINTER_DENIALS 4ULL
#define MB_MONITOR_MAX_YIELDS 2000000u
#define MB_KERNEL_CANARY 0x4C4152414D454D31ULL

volatile uint64_t larativa_memory_boundary_kernel_canary = MB_KERNEL_CANARY;

extern const uint8_t larativa_mb_kernel_read_start[], larativa_mb_kernel_read_end[], larativa_mb_kernel_read_patch[];
extern const uint8_t larativa_mb_kernel_write_start[], larativa_mb_kernel_write_end[], larativa_mb_kernel_write_patch[];
extern const uint8_t larativa_mb_process_read_start[], larativa_mb_process_read_end[], larativa_mb_process_read_patch[];
extern const uint8_t larativa_mb_process_write_start[], larativa_mb_process_write_end[], larativa_mb_process_write_patch[];
extern const uint8_t larativa_mb_port_io_start[], larativa_mb_port_io_end[];
extern const uint8_t larativa_mb_mmio_read_start[], larativa_mb_mmio_read_end[], larativa_mb_mmio_read_patch[];
extern const uint8_t larativa_mb_private_owner_start[], larativa_mb_private_owner_end[], larativa_mb_private_owner_patch[];
extern const uint8_t larativa_mb_bad_write_start[], larativa_mb_bad_write_end[], larativa_mb_bad_write_patch[];

static uint32_t g_test_tasks[8];
static uint64_t g_page_faults_before;
static uint64_t g_general_protection_before;
static uint64_t g_syscall_pointer_before;
static bool g_tests_prepared;

static uint64_t image_patch_offset(const uint8_t *start, const uint8_t *patch) {
    uintptr_t start_address = (uintptr_t)start;
    uintptr_t patch_address = (uintptr_t)patch;
    return patch_address >= start_address ? (uint64_t)(patch_address - start_address) : UINT64_MAX;
}

static uint32_t spawn_fixture(const uint8_t *start, const uint8_t *end,
                              const uint8_t *patch, uint64_t patch_value,
                              uint64_t private_page_offset, const char *name) {
    if (!start || !end || end <= start) return UINT32_MAX;
    uint64_t patch_offset = patch ? image_patch_offset(start, patch) : UINT64_MAX;
    if (patch && patch_offset == UINT64_MAX) return UINT32_MAX;
    return larativa_process_spawn_memory_test_image(start, (uint64_t)(end - start),
        name, patch_offset, patch_value, private_page_offset);
}

static bool all_test_processes_reaped(void) {
    for (uint32_t i = 0; i < (uint32_t)(sizeof(g_test_tasks) / sizeof(g_test_tasks[0])); ++i) {
        if (g_test_tasks[i] != UINT32_MAX && larativa_process_task_active(g_test_tasks[i]))
            return false;
    }
    return true;
}

static void emit_fail(const char *reason) {
    larativa_serial_write("[FAIL] MB_MEMORY_BOUNDARY ");
    larativa_serial_write(reason);
    larativa_serial_write("\n");
}

static void emit_pass(const char *reason) {
    larativa_serial_write("[PASS] MB_MEMORY_BOUNDARY ");
    larativa_serial_write(reason);
    larativa_serial_write("\n");
}

static void LARATIVA_MS_ABI memory_boundary_monitor(void *argument) {
    (void)argument;
    uint32_t yields = 0;
    while (!all_test_processes_reaped() && yields < MB_MONITOR_MAX_YIELDS) {
        ++yields;
        larativa_scheduler_yield();
    }
    if (!all_test_processes_reaped()) {
        emit_fail("TIMEOUT_WAITING_FOR_RING3_PROCESSES");
        larativa_scheduler_task_exit();
        return;
    }

    uint64_t page_faults = larativa_security_event_count(LARATIVA_SECURITY_USER_PAGE_FAULT) -
                           g_page_faults_before;
    uint64_t general_protection =
        larativa_security_event_count(LARATIVA_SECURITY_USER_GENERAL_PROTECTION) -
        g_general_protection_before;
    uint64_t pointer_denials =
        larativa_security_event_count(LARATIVA_SECURITY_USER_SYSCALL_POINTER) -
        g_syscall_pointer_before;

    if (larativa_memory_boundary_kernel_canary != MB_KERNEL_CANARY) {
        emit_fail("KERNEL_CANARY_CHANGED");
        larativa_scheduler_task_exit();
        return;
    }
    emit_pass("KERNEL_CANARY_UNCHANGED");

    if (page_faults != MB_EXPECTED_PAGE_FAULTS) {
        larativa_serial_write("[FAIL] MB_MEMORY_BOUNDARY expected_page_faults=");
        larativa_serial_write_u64(MB_EXPECTED_PAGE_FAULTS);
        larativa_serial_write(" actual=");
        larativa_serial_write_u64(page_faults);
        larativa_serial_write("\n");
        larativa_scheduler_task_exit();
        return;
    }
    emit_pass("KERNEL_AND_CROSS_PROCESS_READ_WRITE_AND_MMIO_FAULTS");

    if (general_protection != MB_EXPECTED_GENERAL_PROTECTION) {
        larativa_serial_write("[FAIL] MB_MEMORY_BOUNDARY expected_general_protection=");
        larativa_serial_write_u64(MB_EXPECTED_GENERAL_PROTECTION);
        larativa_serial_write(" actual=");
        larativa_serial_write_u64(general_protection);
        larativa_serial_write("\n");
        larativa_scheduler_task_exit();
        return;
    }
    emit_pass("DIRECT_PORT_IO_GENERAL_PROTECTION");

    if (pointer_denials != MB_EXPECTED_SYSCALL_POINTER_DENIALS) {
        larativa_serial_write("[FAIL] MB_MEMORY_BOUNDARY expected_syscall_pointer_denials=");
        larativa_serial_write_u64(MB_EXPECTED_SYSCALL_POINTER_DENIALS);
        larativa_serial_write(" actual=");
        larativa_serial_write_u64(pointer_denials);
        larativa_serial_write("\n");
        larativa_scheduler_task_exit();
        return;
    }
    emit_pass("WRITE_NULL_UNMAPPED_OVERFLOW_CROSS_PAGE_ALL_EFAULT");

    emit_pass("ALL_RING3_MEMORY_BOUNDARY_NEGATIVE_TESTS");
    larativa_scheduler_task_exit();
    return;
}

bool larativa_memory_boundary_tests_prepare(uint64_t framebuffer_base) {
    if (g_tests_prepared || framebuffer_base == 0u || !larativa_vmm_nx_available()) {
        emit_fail("TEST_SETUP_PRECONDITION");
        return false;
    }
    g_tests_prepared = true;
    for (uint32_t i = 0; i < (uint32_t)(sizeof(g_test_tasks) / sizeof(g_test_tasks[0])); ++i)
        g_test_tasks[i] = UINT32_MAX;

    g_page_faults_before = larativa_security_event_count(LARATIVA_SECURITY_USER_PAGE_FAULT);
    g_general_protection_before =
        larativa_security_event_count(LARATIVA_SECURITY_USER_GENERAL_PROTECTION);
    g_syscall_pointer_before =
        larativa_security_event_count(LARATIVA_SECURITY_USER_SYSCALL_POINTER);

    uint32_t index = 0;
    g_test_tasks[index++] = spawn_fixture(larativa_mb_private_owner_start,
        larativa_mb_private_owner_end, larativa_mb_private_owner_patch,
        UINT64_MAX - 1u, MB_PRIVATE_PAGE_OFFSET, "mb-private-owner-b");
    g_test_tasks[index++] = spawn_fixture(larativa_mb_kernel_read_start,
        larativa_mb_kernel_read_end, larativa_mb_kernel_read_patch,
        (uint64_t)(uintptr_t)&larativa_memory_boundary_kernel_canary, 0u, "mb-kernel-read");
    g_test_tasks[index++] = spawn_fixture(larativa_mb_kernel_write_start,
        larativa_mb_kernel_write_end, larativa_mb_kernel_write_patch,
        (uint64_t)(uintptr_t)&larativa_memory_boundary_kernel_canary, 0u, "mb-kernel-write");
    g_test_tasks[index++] = spawn_fixture(larativa_mb_process_read_start,
        larativa_mb_process_read_end, larativa_mb_process_read_patch,
        UINT64_MAX - 1u, 0u, "mb-process-read-b");
    g_test_tasks[index++] = spawn_fixture(larativa_mb_process_write_start,
        larativa_mb_process_write_end, larativa_mb_process_write_patch,
        UINT64_MAX - 1u, 0u, "mb-process-write-b");
    g_test_tasks[index++] = spawn_fixture(larativa_mb_port_io_start,
        larativa_mb_port_io_end, NULL, 0u, 0u, "mb-port-io");
    g_test_tasks[index++] = spawn_fixture(larativa_mb_mmio_read_start,
        larativa_mb_mmio_read_end, larativa_mb_mmio_read_patch,
        framebuffer_base, 0u, "mb-mmio-read");
    g_test_tasks[index++] = spawn_fixture(larativa_mb_bad_write_start,
        larativa_mb_bad_write_end, larativa_mb_bad_write_patch,
        UINT64_MAX, 0u, "mb-syscall-invalid-write");

    for (uint32_t i = 0; i < index; ++i) {
        if (g_test_tasks[i] == UINT32_MAX) {
            emit_fail("RING3_FIXTURE_SPAWN");
            return false;
        }
    }

    uint32_t monitor = larativa_scheduler_create_task("memory-boundary-monitor",
        memory_boundary_monitor, NULL, 4u);
    if (monitor == UINT32_MAX) {
        emit_fail("MONITOR_TASK_CREATE");
        return false;
    }
    larativa_serial_write("[SECURITY-TEST] M10 ring-3 memory-boundary fixtures prepared; tasks=");
    larativa_serial_write_u64(index);
    larativa_serial_write("; monitor=");
    larativa_serial_write_u64(monitor);
    larativa_serial_write("\n");
    return true;
}

#endif
