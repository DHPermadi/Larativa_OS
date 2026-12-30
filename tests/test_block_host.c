#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../kernel/storage/block.h"
#include "../kernel/drivers/storage/nvme.h"

#define TEST_SECTOR 512u
#define TEST_BLOCKS 32u
static uint8_t fake_disk[TEST_SECTOR * TEST_BLOCKS];
static larativa_nvme_info_t fake_info = {
    .present = true, .controller_ready = true, .namespace_ready = true,
    .read_only = true, .logical_block_size = TEST_SECTOR,
    .namespace_blocks = TEST_BLOCKS, .queue_depth = 16u
};

const larativa_nvme_info_t *larativa_nvme_get_info(void) { return &fake_info; }
bool larativa_nvme_read_one(uint64_t lba, void *buffer) {
    if (lba >= TEST_BLOCKS || !buffer || ((uintptr_t)buffer & 4095u)) return false;
    memcpy(buffer, fake_disk + lba * TEST_SECTOR, TEST_SECTOR);
    return true;
}
bool larativa_nvme_write_one(uint64_t lba, const void *buffer) {
    if (fake_info.read_only || lba >= TEST_BLOCKS || !buffer || ((uintptr_t)buffer & 4095u)) return false;
    memcpy(fake_disk + lba * TEST_SECTOR, buffer, TEST_SECTOR);
    return true;
}
bool larativa_nvme_flush(void) { return !fake_info.read_only; }
bool larativa_nvme_set_write_enabled(bool enabled) {
    fake_info.read_only = !enabled;
    return true;
}
uint64_t larativa_phys_alloc_pages(uint64_t pages, uint64_t alignment, const char *tag, bool persistent) {
    (void)alignment; (void)tag; (void)persistent;
    void *memory = aligned_alloc(4096u, (size_t)pages * 4096u);
    return (uint64_t)(uintptr_t)memory;
}
void larativa_serial_write(const char *text) { (void)text; }
void larativa_serial_write_u64(uint64_t value) { (void)value; }

int main(void) {
    for (uint32_t i = 0; i < sizeof(fake_disk); ++i) fake_disk[i] = (uint8_t)(i * 17u + 3u);
    if (!larativa_block_init() || !larativa_block_is_available()) return 1;
    uint8_t output[12] = {0};
    if (!larativa_block_read_bytes(510u, output, sizeof(output))) return 2;
    if (memcmp(output, fake_disk + 510u, sizeof(output)) != 0) return 3;
    if (larativa_block_read_bytes(sizeof(fake_disk) - 2u, output, 4u)) return 4;
    if (!larativa_block_get_info()->read_only || larativa_block_get_info()->block_count != TEST_BLOCKS) return 5;
    const uint8_t patch[7] = {0xD1,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7};
    if (larativa_block_write_bytes(509u, patch, sizeof(patch))) return 6; /* default deny */
    if (!larativa_block_set_write_enabled(true)) return 7;
    if (!larativa_block_write_bytes(509u, patch, sizeof(patch))) return 8;
    if (memcmp(fake_disk + 509u, patch, sizeof(patch)) != 0) return 9;
    if (!larativa_block_set_write_enabled(false)) return 10;
    if (larativa_block_write_bytes(509u, patch, sizeof(patch))) return 11;
    if (larativa_block_write_bytes(sizeof(fake_disk) - 1u, patch, sizeof(patch))) return 12;
    puts("PASS: block service aligned DMA bounce, cross-sector reads, explicit write gate, RMW writes, flush and bounds");
    return 0;
}
