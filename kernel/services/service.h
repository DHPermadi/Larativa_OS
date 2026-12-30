#ifndef LARATIVA_SERVICE_H
#define LARATIVA_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LARATIVA_SERVICE_ID_STORAGE = 0,
    LARATIVA_SERVICE_ID_LARAFS,
    LARATIVA_SERVICE_ID_TMPFS,
    LARATIVA_SERVICE_ID_VFS,
    LARATIVA_SERVICE_ID_DIAGNOSTICS
} larativa_service_id_t;

typedef enum {
    LARATIVA_SERVICE_STOPPED = 0,
    LARATIVA_SERVICE_STARTING,
    LARATIVA_SERVICE_RUNNING,
    LARATIVA_SERVICE_DEGRADED,
    LARATIVA_SERVICE_FAILED,
    LARATIVA_SERVICE_BLOCKED
} larativa_service_state_t;

bool larativa_services_init(void);
uint32_t larativa_services_count(void);
const char *larativa_service_name(uint32_t index);
larativa_service_state_t larativa_service_state(uint32_t index);
void larativa_services_dump(void);

#endif
