#include "block.h"
#include "../drivers/storage/nvme.h"
#include "../mm/memory.h"
#include "../include/larativa_kernel.h"

static larativa_block_device_info_t g_device;
static uint64_t g_bounce_physical;
static uint8_t *g_bounce;
static bool g_initialized;
static bool g_io_busy;

static void zero_bytes(void *memory, uint64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)memory;
    for (uint64_t i = 0; i < length; ++i) bytes[i] = 0;
}

static void copy_bytes(void *destination, const void *source, uint64_t length) {
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    for (uint64_t i = 0; i < length; ++i) out[i] = in[i];
}

bool larativa_block_init(void) {
    if (g_initialized) return true;
    g_initialized = true;
    zero_bytes(&g_device, sizeof(g_device));
    const larativa_nvme_info_t *nvme = larativa_nvme_get_info();
    if (!nvme || !nvme->namespace_ready) {
        larativa_serial_write("[BLOCK] No ready NVMe namespace; block storage is unavailable.\n");
        return true; /* Optional hardware: the system can still boot with tmpfs. */
    }
    if (!nvme->read_only || nvme->logical_block_size == 0 ||
        nvme->logical_block_size > LARATIVA_PAGE_SIZE ||
        (nvme->logical_block_size & (nvme->logical_block_size - 1u)) != 0u) {
        larativa_serial_write("[BLOCK] NVMe geometry or read-only policy is unsupported.\n");
        return false;
    }

    g_bounce_physical = larativa_phys_alloc_pages(1, 1, "block-read-bounce", true);
    if (!g_bounce_physical) {
        larativa_serial_write("[BLOCK] Could not allocate a page-aligned read bounce buffer.\n");
        return false;
    }
    g_bounce = (uint8_t *)(uintptr_t)g_bounce_physical;
    zero_bytes(g_bounce, LARATIVA_PAGE_SIZE);

    g_device.present = true;
    g_device.read_only = true;
    g_device.logical_block_size = nvme->logical_block_size;
    g_device.block_count = nvme->namespace_blocks;
    for (uint32_t i = 0; i < sizeof(g_device.model) - 1u && nvme->model[i]; ++i)
        g_device.model[i] = nvme->model[i];

    larativa_serial_write("[BLOCK] Read-only block device registered; block bytes: ");
    larativa_serial_write_u64(g_device.logical_block_size);
    larativa_serial_write("; blocks: ");
    larativa_serial_write_u64(g_device.block_count);
    larativa_serial_write(".\n");
    return true;
}

bool larativa_block_is_available(void) {
    return g_initialized && g_device.present && g_bounce != NULL;
}

const larativa_block_device_info_t *larativa_block_get_info(void) {
    return &g_device;
}

bool larativa_block_read_bytes(uint64_t byte_offset, void *destination, uint64_t length) {
    if (!larativa_block_is_available() || (!destination && length != 0u)) return false;
    if (length == 0u) return true;
    uint64_t capacity = g_device.block_count * (uint64_t)g_device.logical_block_size;
    if (g_device.block_count != 0u && capacity / g_device.block_count != g_device.logical_block_size)
        return false;
    if (byte_offset > capacity || length > capacity - byte_offset) return false;
    if (g_io_busy) return false; /* Single-core polling backend: reject re-entrant I/O. */

    g_io_busy = true;
    uint8_t *out = (uint8_t *)destination;
    uint64_t remaining = length;
    uint64_t cursor = byte_offset;
    bool success = true;
    const uint32_t block_size = g_device.logical_block_size;

    while (remaining != 0u) {
        uint64_t lba = cursor / block_size;
        uint32_t in_block = (uint32_t)(cursor % block_size);
        uint32_t chunk = block_size - in_block;
        if ((uint64_t)chunk > remaining) chunk = (uint32_t)remaining;
        if (!larativa_nvme_read_one(lba, g_bounce)) {
            success = false;
            break;
        }
        copy_bytes(out, g_bounce + in_block, chunk);
        out += chunk;
        cursor += chunk;
        remaining -= chunk;
    }

    g_io_busy = false;
    return success;
}

bool larativa_block_set_write_enabled(bool enabled) {
    if (!larativa_block_is_available()) return false;
    if (g_io_busy) return false;
    if (!larativa_nvme_set_write_enabled(enabled)) return false;
    g_device.read_only = !enabled;
    larativa_serial_write(enabled
        ? "[BLOCK] WARNING: persistent block writes explicitly enabled.\n"
        : "[BLOCK] Persistent block writes disabled.\n");
    return true;
}

bool larativa_block_write_bytes(uint64_t byte_offset, const void *source, uint64_t length) {
    if (!larativa_block_is_available() || g_device.read_only || (!source && length != 0u)) return false;
    if (length == 0u) return true;
    uint64_t capacity = g_device.block_count * (uint64_t)g_device.logical_block_size;
    if (g_device.block_count != 0u && capacity / g_device.block_count != g_device.logical_block_size)
        return false;
    if (byte_offset > capacity || length > capacity - byte_offset || g_io_busy) return false;
    if (g_device.logical_block_size > LARATIVA_PAGE_SIZE ||
        (g_device.logical_block_size & (g_device.logical_block_size - 1u)) != 0u) return false;

    g_io_busy = true;
    const uint8_t *input = (const uint8_t *)source;
    uint64_t cursor = byte_offset;
    uint64_t remaining = length;
    bool success = true;
    const uint32_t block_size = g_device.logical_block_size;
    while (remaining != 0u) {
        uint64_t lba = cursor / block_size;
        uint32_t in_block = (uint32_t)(cursor % block_size);
        uint32_t chunk = block_size - in_block;
        if ((uint64_t)chunk > remaining) chunk = (uint32_t)remaining;
        if (in_block != 0u || chunk != block_size) {
            if (!larativa_nvme_read_one(lba, g_bounce)) { success = false; break; }
        } else {
            zero_bytes(g_bounce, block_size);
        }
        copy_bytes(g_bounce + in_block, input, chunk);
        if (!larativa_nvme_write_one(lba, g_bounce)) { success = false; break; }
        input += chunk;
        cursor += chunk;
        remaining -= chunk;
    }
    if (success) success = larativa_nvme_flush();
    g_io_busy = false;
    return success;
}

bool larativa_block_flush(void) {
    if (!larativa_block_is_available() || g_device.read_only || g_io_busy) return false;
    g_io_busy = true;
    bool result = larativa_nvme_flush();
    g_io_busy = false;
    return result;
}

void larativa_block_dump_info(void) {
    larativa_serial_write("\n[BLOCK] Storage service\n");
    larativa_serial_write("  Available: ");
    larativa_serial_write(larativa_block_is_available() ? "yes\n" : "no\n");
    larativa_serial_write("  Write access: "); larativa_serial_write(g_device.read_only ? "disabled (default)\n" : "ENABLED BY KERNEL POLICY\n");
    if (g_device.present) {
        larativa_serial_write("  Device: "); larativa_serial_write(g_device.model);
        larativa_serial_write("\n  Logical block size: "); larativa_serial_write_u64(g_device.logical_block_size);
        larativa_serial_write("\n  Capacity (bytes): ");
        larativa_serial_write_u64(g_device.block_count * (uint64_t)g_device.logical_block_size);
        larativa_serial_write("\n");
    }
}
