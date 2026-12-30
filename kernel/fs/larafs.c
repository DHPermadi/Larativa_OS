#include "larafs.h"
#include "../storage/block.h"
#include "../include/larativa_kernel.h"

#define LARAFS_VERSION 1u
#define LARAFS_FLAG_DIRECTORY (1u << 0)
#define LARAFS_FLAG_FILE (1u << 1)
#define LARAFS_ROOT_INODE 1ULL

/* LARAFS v1 is an original, fixed-block, extent-based read-only mount format. */
typedef struct __attribute__((packed)) {
    char magic[8];                 /* "LARAFS1\0" */
    uint32_t version;
    uint32_t header_size;
    uint32_t block_size;
    uint32_t flags;
    uint64_t volume_blocks;
    uint64_t inode_table_block;
    uint32_t inode_count;
    uint32_t inode_record_size;
    uint64_t data_start_block;
    uint64_t root_inode;
    uint8_t volume_id[16];
    char label[32];
    uint32_t checksum;
    uint8_t reserved[12];
} larafs_superblock_t;

_Static_assert(sizeof(larafs_superblock_t) == 128u, "LARAFS superblock must be 128 bytes");

typedef struct __attribute__((packed)) {
    uint64_t inode;
    uint64_t parent_inode;
    uint64_t size_bytes;
    uint64_t extent_start_block;
    uint64_t extent_block_count;
    uint32_t flags;
    uint32_t mode;
    char name[64];
    uint32_t checksum;
    uint8_t reserved[12];
} larafs_inode_t;

_Static_assert(sizeof(larafs_inode_t) == 128u, "LARAFS inode must be 128 bytes");

static larafs_superblock_t g_superblock;
static larafs_inode_t g_inodes[LARATIVA_LARAFS_MAX_INODES];
static uint8_t g_superblock_page[LARATIVA_LARAFS_BLOCK_SIZE] __attribute__((aligned(4096)));
static uint8_t g_inode_bytes[LARATIVA_LARAFS_MAX_INODES * sizeof(larafs_inode_t)] __attribute__((aligned(16)));
static bool g_mounted;

static void zero_bytes(void *memory, uint64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)memory;
    for (uint64_t i = 0; i < length; ++i) bytes[i] = 0;
}

static void copy_bytes(void *destination, const void *source, uint64_t length) {
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    for (uint64_t i = 0; i < length; ++i) out[i] = in[i];
}

static uint32_t crc32(const void *data, uint32_t length) {
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (uint32_t bit = 0; bit < 8u; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}

static bool safe_mul_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (!out || (a != 0u && b > UINT64_MAX / a)) return false;
    *out = a * b;
    return true;
}

static bool name_is_valid(const char name[64], bool root) {
    if (root) return name[0] == '/' && name[1] == '\0';
    uint32_t length = 0;
    while (length < 64u && name[length] != '\0') {
        if (name[length] == '/' || name[length] == '\\') return false;
        ++length;
    }
    if (length == 0u || length == 64u) return false;
    if ((length == 1u && name[0] == '.') ||
        (length == 2u && name[0] == '.' && name[1] == '.')) return false;
    return true;
}

static larafs_inode_t *find_inode(uint64_t id) {
    for (uint32_t i = 0; i < g_superblock.inode_count; ++i)
        if (g_inodes[i].inode == id) return &g_inodes[i];
    return NULL;
}

static larafs_inode_t *find_child(uint64_t parent, const char *name, uint32_t length) {
    for (uint32_t i = 0; i < g_superblock.inode_count; ++i) {
        larafs_inode_t *inode = &g_inodes[i];
        if (inode->parent_inode != parent) continue;
        uint32_t name_length = 0;
        while (name_length < 64u && inode->name[name_length]) ++name_length;
        if (name_length != length) continue;
        uint32_t j = 0;
        while (j < length && inode->name[j] == name[j]) ++j;
        if (j == length) return inode;
    }
    return NULL;
}

static larafs_inode_t *resolve_path(const char *path) {
    if (!g_mounted || !path || path[0] != '/') return NULL;
    larafs_inode_t *current = find_inode(g_superblock.root_inode);
    if (!current) return NULL;
    uint32_t cursor = 1u;
    while (path[cursor]) {
        if (cursor >= LARATIVA_FS_PATH_MAX) return NULL;
        while (path[cursor] == '/') {
            if (cursor >= LARATIVA_FS_PATH_MAX) return NULL;
            ++cursor;
        }
        if (!path[cursor]) break;
        uint32_t start = cursor;
        while (path[cursor] && path[cursor] != '/') {
            if (cursor >= LARATIVA_FS_PATH_MAX) return NULL;
            ++cursor;
        }
        uint32_t length = cursor - start;
        if (length == 0u || length > LARATIVA_FS_NAME_MAX ||
            (length == 1u && path[start] == '.') ||
            (length == 2u && path[start] == '.' && path[start + 1u] == '.')) return NULL;
        if (!(current->flags & LARAFS_FLAG_DIRECTORY)) return NULL;
        current = find_child(current->inode, path + start, length);
        if (!current) return NULL;
    }
    return current;
}

static bool validate_inode(const larafs_inode_t *inode, uint64_t volume_blocks,
                           uint64_t data_start, bool is_root) {
    if (inode->inode == 0u || !name_is_valid(inode->name, is_root)) return false;
    if (inode->flags != LARAFS_FLAG_FILE && inode->flags != LARAFS_FLAG_DIRECTORY) return false;
    larafs_inode_t copy;
    copy_bytes(&copy, inode, sizeof(copy));
    uint32_t expected = copy.checksum;
    copy.checksum = 0;
    if (crc32(&copy, sizeof(copy)) != expected) return false;
    if (inode->flags & LARAFS_FLAG_DIRECTORY)
        return inode->size_bytes == 0u && inode->extent_start_block == 0u &&
               inode->extent_block_count == 0u;
    uint64_t extent_end;
    uint64_t extent_capacity;
    if (inode->size_bytes == 0u)
        return inode->extent_start_block == 0u && inode->extent_block_count == 0u;
    if (inode->extent_start_block < data_start || inode->extent_block_count == 0u ||
        !safe_mul_u64(inode->extent_block_count, LARATIVA_LARAFS_BLOCK_SIZE, &extent_capacity) ||
        inode->size_bytes > extent_capacity ||
        inode->extent_start_block > UINT64_MAX - inode->extent_block_count) return false;
    extent_end = inode->extent_start_block + inode->extent_block_count;
    return extent_end <= volume_blocks;
}

bool larativa_larafs_mount(void) {
    g_mounted = false;
    zero_bytes(&g_superblock, sizeof(g_superblock));
    zero_bytes(g_inodes, sizeof(g_inodes));
    if (!larativa_block_is_available()) return false;

    const larativa_block_device_info_t *device = larativa_block_get_info();
    if (!device || !device->present) return false;
    uint64_t device_bytes;
    if (!safe_mul_u64(device->block_count, device->logical_block_size, &device_bytes)) return false;
    if (device_bytes < LARATIVA_LARAFS_SUPERBLOCK_OFFSET + LARATIVA_LARAFS_BLOCK_SIZE) return false;

    if (!larativa_block_read_bytes(LARATIVA_LARAFS_SUPERBLOCK_OFFSET,
                                   g_superblock_page, sizeof(g_superblock_page))) return false;
    copy_bytes(&g_superblock, g_superblock_page, sizeof(g_superblock));
    if (g_superblock.magic[0] != 'L' || g_superblock.magic[1] != 'A' ||
        g_superblock.magic[2] != 'R' || g_superblock.magic[3] != 'A' ||
        g_superblock.magic[4] != 'F' || g_superblock.magic[5] != 'S' ||
        g_superblock.magic[6] != '1' || g_superblock.magic[7] != '\0' ||
        g_superblock.version != LARAFS_VERSION ||
        g_superblock.header_size != sizeof(larafs_superblock_t) ||
        g_superblock.flags != 0u ||
        g_superblock.block_size != LARATIVA_LARAFS_BLOCK_SIZE ||
        g_superblock.inode_record_size != sizeof(larafs_inode_t) ||
        g_superblock.inode_count == 0u || g_superblock.inode_count > LARATIVA_LARAFS_MAX_INODES ||
        g_superblock.root_inode != LARAFS_ROOT_INODE) return false;
    bool label_terminated = false;
    for (uint32_t i = 0; i < sizeof(g_superblock.label); ++i)
        if (g_superblock.label[i] == '\0') { label_terminated = true; break; }
    if (!label_terminated) return false;

    larafs_superblock_t checked;
    copy_bytes(&checked, &g_superblock, sizeof(checked));
    uint32_t expected_super_crc = checked.checksum;
    checked.checksum = 0;
    if (crc32(&checked, sizeof(checked)) != expected_super_crc) return false;

    uint64_t volume_bytes;
    uint64_t table_bytes;
    uint64_t table_blocks;
    if (!safe_mul_u64(g_superblock.volume_blocks, g_superblock.block_size, &volume_bytes) ||
        volume_bytes > device_bytes || g_superblock.volume_blocks < 3u ||
        !safe_mul_u64(g_superblock.inode_count, sizeof(larafs_inode_t), &table_bytes)) return false;
    table_blocks = (table_bytes + g_superblock.block_size - 1u) / g_superblock.block_size;
    if (g_superblock.inode_table_block < 2u ||
        g_superblock.inode_table_block > UINT64_MAX - table_blocks ||
        g_superblock.inode_table_block + table_blocks > g_superblock.data_start_block ||
        g_superblock.data_start_block >= g_superblock.volume_blocks) return false;

    uint64_t table_offset;
    if (!safe_mul_u64(g_superblock.inode_table_block, g_superblock.block_size, &table_offset) ||
        !larativa_block_read_bytes(table_offset, g_inode_bytes, table_bytes)) return false;
    copy_bytes(g_inodes, g_inode_bytes, table_bytes);

    larafs_inode_t *root = NULL;
    for (uint32_t i = 0; i < g_superblock.inode_count; ++i) {
        bool is_root = g_inodes[i].inode == g_superblock.root_inode;
        if (!validate_inode(&g_inodes[i], g_superblock.volume_blocks,
                             g_superblock.data_start_block, is_root)) return false;
        if (is_root) root = &g_inodes[i];
        for (uint32_t j = 0; j < i; ++j)
            if (g_inodes[j].inode == g_inodes[i].inode) return false;
    }
    if (!root || !(root->flags & LARAFS_FLAG_DIRECTORY) || root->parent_inode != root->inode)
        return false;

    bool reachable[LARATIVA_LARAFS_MAX_INODES];
    for (uint32_t i = 0; i < LARATIVA_LARAFS_MAX_INODES; ++i) reachable[i] = false;
    uint32_t root_index = (uint32_t)(root - g_inodes);
    reachable[root_index] = true;
    bool reachability_changed = true;
    while (reachability_changed) {
        reachability_changed = false;
        for (uint32_t i = 0; i < g_superblock.inode_count; ++i) {
            if (reachable[i]) continue;
            for (uint32_t j = 0; j < g_superblock.inode_count; ++j) {
                if (reachable[j] && (g_inodes[j].flags & LARAFS_FLAG_DIRECTORY) &&
                    g_inodes[i].parent_inode == g_inodes[j].inode) {
                    reachable[i] = true;
                    reachability_changed = true;
                    break;
                }
            }
        }
    }

    for (uint32_t i = 0; i < g_superblock.inode_count; ++i) {
        if (!reachable[i]) return false; /* Reject orphaned nodes and parent cycles. */
        if (g_inodes[i].inode == root->inode) continue;
        larafs_inode_t *parent = find_inode(g_inodes[i].parent_inode);
        if (!parent || !(parent->flags & LARAFS_FLAG_DIRECTORY)) return false;
        uint32_t child_name_length = 0;
        while (child_name_length < 64u && g_inodes[i].name[child_name_length]) ++child_name_length;
        for (uint32_t j = 0; j < i; ++j) {
            if (g_inodes[j].parent_inode != g_inodes[i].parent_inode) continue;
            uint32_t other_length = 0;
            while (other_length < 64u && g_inodes[j].name[other_length]) ++other_length;
            if (other_length != child_name_length) continue;
            uint32_t k = 0;
            while (k < child_name_length && g_inodes[j].name[k] == g_inodes[i].name[k]) ++k;
            if (k == child_name_length) return false; /* No ambiguous duplicate sibling paths. */
        }
        if (g_inodes[i].flags & LARAFS_FLAG_FILE) {
            uint64_t this_end = g_inodes[i].extent_start_block + g_inodes[i].extent_block_count;
            for (uint32_t j = 0; j < i; ++j) {
                if (!(g_inodes[j].flags & LARAFS_FLAG_FILE) || g_inodes[j].extent_block_count == 0u)
                    continue;
                uint64_t other_end = g_inodes[j].extent_start_block + g_inodes[j].extent_block_count;
                if (g_inodes[i].extent_block_count != 0u &&
                    g_inodes[i].extent_start_block < other_end &&
                    g_inodes[j].extent_start_block < this_end) return false;
            }
        }
    }
    g_mounted = true;
    larativa_serial_write(larativa_block_get_info()->read_only
        ? "[LARAFS] Mounted LARAFS v1 read-only; label: "
        : "[LARAFS] Mounted LARAFS v1 with existing-file in-place writes; label: ");
    larativa_serial_write(g_superblock.label);
    larativa_serial_write("; inodes: ");
    larativa_serial_write_u64(g_superblock.inode_count);
    larativa_serial_write(".\n");
    return true;
}

bool larativa_larafs_is_mounted(void) { return g_mounted; }

bool larativa_larafs_is_read_only(void) {
    const larativa_block_device_info_t *device = larativa_block_get_info();
    return !g_mounted || !device || device->read_only;
}

static void fill_dirent(const larafs_inode_t *inode, larativa_fs_dirent_t *out) {
    if (!inode || !out) return;
    out->inode = inode->inode;
    out->size = inode->size_bytes;
    out->type = (inode->flags & LARAFS_FLAG_DIRECTORY)
        ? LARATIVA_FS_NODE_DIRECTORY : LARATIVA_FS_NODE_FILE;
    out->read_only = larativa_larafs_is_read_only();
    for (uint32_t i = 0; i <= LARATIVA_FS_NAME_MAX; ++i) {
        out->name[i] = inode->name[i];
        if (!inode->name[i]) break;
    }
}

bool larativa_larafs_stat(const char *path, larativa_fs_dirent_t *out_entry) {
    if (!out_entry) return false;
    larafs_inode_t *inode = resolve_path(path);
    if (!inode) return false;
    fill_dirent(inode, out_entry);
    return true;
}

bool larativa_larafs_list(const char *path, larativa_fs_dirent_t *entries,
                          uint32_t capacity, uint32_t *out_count) {
    if (!out_count || (!entries && capacity != 0u)) return false;
    *out_count = 0;
    larafs_inode_t *directory = resolve_path(path);
    if (!directory || !(directory->flags & LARAFS_FLAG_DIRECTORY)) return false;
    for (uint32_t i = 0; i < g_superblock.inode_count && *out_count < capacity; ++i) {
        if (g_inodes[i].parent_inode == directory->inode && g_inodes[i].inode != directory->inode)
            fill_dirent(&g_inodes[i], &entries[(*out_count)++]);
    }
    return true;
}

bool larativa_larafs_read(const char *path, uint64_t offset, void *buffer,
                          uint64_t length, uint64_t *out_read) {
    if (out_read) *out_read = 0;
    if (!buffer && length != 0u) return false;
    larafs_inode_t *inode = resolve_path(path);
    if (!inode || !(inode->flags & LARAFS_FLAG_FILE) || offset > inode->size_bytes) return false;
    uint64_t available = inode->size_bytes - offset;
    uint64_t amount = length < available ? length : available;
    if (amount == 0u) return true;
    uint64_t base;
    uint64_t byte_offset;
    if (!safe_mul_u64(inode->extent_start_block, LARATIVA_LARAFS_BLOCK_SIZE, &base) ||
        base > UINT64_MAX - offset) return false;
    byte_offset = base + offset;
    if (!larativa_block_read_bytes(byte_offset, buffer, amount)) return false;
    if (out_read) *out_read = amount;
    return true;
}

void larativa_larafs_dump_info(void) {
    larativa_serial_write("\n[LARAFS] Filesystem status\n");
    larativa_serial_write("  Mounted: "); larativa_serial_write(g_mounted ? "yes\n" : "no\n");
    larativa_serial_write("  Format: LARAFS v1 / 4096-byte blocks\n");
    larativa_serial_write("  Mount mode: ");
    larativa_serial_write(larativa_larafs_is_read_only()
        ? "read-only (default)\n"
        : "existing-file in-place writes enabled\n");
    larativa_serial_write("  Metadata/create/delete/resize: read-only; no journal/COW recovery\n");
    if (g_mounted) {
        larativa_serial_write("  Label: "); larativa_serial_write(g_superblock.label);
        larativa_serial_write("\n  Inodes: "); larativa_serial_write_u64(g_superblock.inode_count);
        larativa_serial_write("\n  Volume blocks: "); larativa_serial_write_u64(g_superblock.volume_blocks);
        larativa_serial_write("\n");
    }
}


bool larativa_larafs_write(const char *path, uint64_t offset, const void *buffer,
                           uint64_t length, uint64_t *out_written) {
    if (out_written) *out_written = 0;
    if (!buffer && length != 0u) return false;
    if (!g_mounted || larativa_larafs_is_read_only()) return false;
    larafs_inode_t *inode = resolve_path(path);
    if (!inode || !(inode->flags & LARAFS_FLAG_FILE) || offset > inode->size_bytes) return false;
    uint64_t available = inode->size_bytes - offset;
    if (length > available) return false;
    uint64_t amount = length;
    if (amount == 0u) return true;
    uint64_t base, byte_offset;
    if (!safe_mul_u64(inode->extent_start_block, LARATIVA_LARAFS_BLOCK_SIZE, &base) ||
        base > UINT64_MAX - offset) return false;
    byte_offset = base + offset;
    if (!larativa_block_write_bytes(byte_offset, buffer, amount)) return false;
    /* Block writes use FUA per sector and issue a namespace flush before returning. */
    if (out_written) *out_written = amount;
    return true;
}
