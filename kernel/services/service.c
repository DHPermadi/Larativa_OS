#include "service.h"
#include "../storage/block.h"
#include "../fs/larafs.h"
#include "../fs/tmpfs.h"
#include "../fs/vfs.h"
#include "../include/larativa_kernel.h"

typedef bool (*service_start_fn)(void);
typedef bool (*service_degraded_fn)(void);

typedef struct {
    const char *name;
    service_start_fn start;
    service_degraded_fn degraded;
    uint32_t required_dependencies;
    larativa_service_state_t state;
} service_record_t;

static bool start_storage(void) { return larativa_block_init(); }
static bool storage_degraded(void) { return !larativa_block_is_available(); }

static bool start_larafs(void) {
    if (!larativa_block_is_available()) return true;
    (void)larativa_larafs_mount();
    return true; /* An absent/unknown disk format is degraded, not boot-fatal. */
}
static bool larafs_degraded(void) { return !larativa_larafs_is_mounted(); }

static bool start_tmpfs(void) { return larativa_tmpfs_init(); }
static bool never_degraded(void) { return false; }
static bool start_vfs(void) { return larativa_vfs_init(larativa_larafs_is_mounted()); }
static bool vfs_degraded(void) { return !larativa_larafs_is_mounted(); }
static bool start_diagnostics(void) { return true; }

#define SERVICE_BIT(index) (1u << (index))
static service_record_t g_services[] = {
    {"storage", start_storage, storage_degraded, 0u, LARATIVA_SERVICE_STOPPED},
    {"larafs", start_larafs, larafs_degraded, SERVICE_BIT(0), LARATIVA_SERVICE_STOPPED},
    {"tmpfs", start_tmpfs, never_degraded, 0u, LARATIVA_SERVICE_STOPPED},
    {"vfs", start_vfs, vfs_degraded, SERVICE_BIT(2), LARATIVA_SERVICE_STOPPED},
    {"diagnostics", start_diagnostics, never_degraded, SERVICE_BIT(3), LARATIVA_SERVICE_STOPPED}
};

static bool g_started;

bool larativa_services_init(void) {
    if (g_started) return true;
    g_started = true;
    const uint32_t count = (uint32_t)(sizeof(g_services) / sizeof(g_services[0]));
    uint32_t failed_mask = 0u;
    bool all_required_started = true;

    larativa_serial_write("\n==============================================\n");
    larativa_serial_write(" LARATIVA OS | SYSTEM SERVICES M6\n");
    larativa_serial_write("==============================================\n");

    for (uint32_t i = 0; i < count; ++i) {
        service_record_t *service = &g_services[i];
        service->state = LARATIVA_SERVICE_STARTING;
        if ((service->required_dependencies & failed_mask) != 0u) {
            service->state = LARATIVA_SERVICE_BLOCKED;
            failed_mask |= SERVICE_BIT(i);
            all_required_started = false;
        } else if (!service->start()) {
            service->state = LARATIVA_SERVICE_FAILED;
            failed_mask |= SERVICE_BIT(i);
            all_required_started = false;
        } else {
            service->state = service->degraded() ? LARATIVA_SERVICE_DEGRADED
                                                 : LARATIVA_SERVICE_RUNNING;
        }
        larativa_serial_write("[SERVICE] "); larativa_serial_write(service->name);
        larativa_serial_write(": ");
        switch (service->state) {
            case LARATIVA_SERVICE_RUNNING: larativa_serial_write("running\n"); break;
            case LARATIVA_SERVICE_DEGRADED: larativa_serial_write("degraded (optional resource unavailable)\n"); break;
            case LARATIVA_SERVICE_FAILED: larativa_serial_write("FAILED\n"); break;
            case LARATIVA_SERVICE_BLOCKED: larativa_serial_write("blocked by failed dependency\n"); break;
            default: larativa_serial_write("invalid state\n"); break;
        }
    }
    larativa_block_dump_info();
    larativa_larafs_dump_info();
    larativa_tmpfs_dump_info();
    larativa_vfs_dump_info();
    larativa_services_dump();
    return all_required_started;
}

uint32_t larativa_services_count(void) {
    return (uint32_t)(sizeof(g_services) / sizeof(g_services[0]));
}

const char *larativa_service_name(uint32_t index) {
    return index < larativa_services_count() ? g_services[index].name : "invalid";
}

larativa_service_state_t larativa_service_state(uint32_t index) {
    return index < larativa_services_count() ? g_services[index].state : LARATIVA_SERVICE_FAILED;
}

void larativa_services_dump(void) {
    larativa_serial_write("\n[SERVICE-MANAGER] Registered internal services: ");
    larativa_serial_write_u64(larativa_services_count());
    larativa_serial_write("\n");
    for (uint32_t i = 0; i < larativa_services_count(); ++i) {
        larativa_serial_write("  - ");
        larativa_serial_write(g_services[i].name);
        larativa_serial_write(": ");
        switch (g_services[i].state) {
            case LARATIVA_SERVICE_RUNNING: larativa_serial_write("RUNNING\n"); break;
            case LARATIVA_SERVICE_DEGRADED: larativa_serial_write("DEGRADED\n"); break;
            case LARATIVA_SERVICE_FAILED: larativa_serial_write("FAILED\n"); break;
            case LARATIVA_SERVICE_BLOCKED: larativa_serial_write("BLOCKED\n"); break;
            case LARATIVA_SERVICE_STARTING: larativa_serial_write("STARTING\n"); break;
            default: larativa_serial_write("STOPPED\n"); break;
        }
    }
}
