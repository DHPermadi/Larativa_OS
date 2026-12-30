#ifndef LARATIVA_NVME_H
#define LARATIVA_NVME_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool present;
    bool controller_ready;
    bool namespace_ready;
    bool read_only;
    uint16_t vendor_id;
    uint16_t device_id;
    uint32_t version;
    uint32_t namespace_id;
    uint64_t namespace_blocks;
    uint32_t logical_block_size;
    uint32_t queue_depth;
    char model[41];
} larativa_nvme_info_t;

bool larativa_nvme_init(void);
#if defined(LARATIVA_NVME_TEST_INJECT_TIMEOUT) || defined(LARATIVA_NVME_TEST_INJECT_BAD_CID)
bool larativa_nvme_fault_injection_test(void);
#endif
bool larativa_nvme_read_one(uint64_t lba, void *page_aligned_buffer);
bool larativa_nvme_write_one(uint64_t lba, const void *page_aligned_buffer);
bool larativa_nvme_flush(void);
/* Writes are disabled by default and require an explicit kernel opt-in. */
bool larativa_nvme_set_write_enabled(bool enabled);
const larativa_nvme_info_t *larativa_nvme_get_info(void);
void larativa_nvme_dump_info(void);

#endif
