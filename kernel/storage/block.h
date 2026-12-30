#ifndef LARATIVA_BLOCK_H
#define LARATIVA_BLOCK_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool present;
    bool read_only;
    uint32_t logical_block_size;
    uint64_t block_count;
    char model[41];
} larativa_block_device_info_t;

/* M6 deliberately exposes read-only block I/O. There is no write/format API. */
bool larativa_block_init(void);
bool larativa_block_is_available(void);
const larativa_block_device_info_t *larativa_block_get_info(void);
bool larativa_block_read_bytes(uint64_t byte_offset, void *destination, uint64_t length);
/* Persistent writes remain disabled until explicit kernel opt-in. */
bool larativa_block_set_write_enabled(bool enabled);
bool larativa_block_write_bytes(uint64_t byte_offset, const void *source, uint64_t length);
bool larativa_block_flush(void);
void larativa_block_dump_info(void);

#endif
