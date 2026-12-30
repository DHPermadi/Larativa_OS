#include "tmpfs.h"
#include "../mm/memory.h"
#include "../include/larativa_kernel.h"

#define TMPFS_NODE_DIRECTORY 1u
#define TMPFS_NODE_FILE 2u
#define TMPFS_MAX_COMPONENTS 16u
#define TMPFS_PAGE_SIZE 4096ULL

typedef struct {
    bool active;
    uint8_t type;
    uint16_t reserved;
    uint32_t parent_index;
    uint64_t size;
    uint64_t capacity;
    uint64_t data_physical;
    char name[LARATIVA_FS_NAME_MAX + 1u];
} tmpfs_node_t;

typedef struct {
    char component[TMPFS_MAX_COMPONENTS][LARATIVA_FS_NAME_MAX + 1u];
    uint32_t count;
} parsed_path_t;

static tmpfs_node_t g_nodes[LARATIVA_TMPFS_MAX_NODES];
static bool g_initialized;

static void zero_bytes(void *memory, uint64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)memory;
    for (uint64_t i = 0; i < length; ++i) bytes[i] = 0;
}

static void copy_bytes(void *destination, const void *source, uint64_t length) {
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    for (uint64_t i = 0; i < length; ++i) out[i] = in[i];
}

static bool parse_path(const char *path, parsed_path_t *parsed) {
    if (!path || !parsed || path[0] != '/') return false;
    zero_bytes(parsed, sizeof(*parsed));
    uint32_t cursor = 1u;
    while (path[cursor]) {
        if (cursor >= LARATIVA_FS_PATH_MAX) return false;
        while (path[cursor] == '/') {
            if (cursor >= LARATIVA_FS_PATH_MAX) return false;
            ++cursor;
        }
        if (!path[cursor]) break;
        uint32_t start = cursor;
        while (path[cursor] && path[cursor] != '/') {
            if (cursor >= LARATIVA_FS_PATH_MAX) return false;
            ++cursor;
        }
        uint32_t length = cursor - start;
        if (length == 0u || length > LARATIVA_FS_NAME_MAX ||
            parsed->count >= TMPFS_MAX_COMPONENTS) return false;
        if ((length == 1u && path[start] == '.') ||
            (length == 2u && path[start] == '.' && path[start + 1u] == '.')) return false;
        for (uint32_t i = 0; i < length; ++i)
            parsed->component[parsed->count][i] = path[start + i];
        parsed->component[parsed->count][length] = '\0';
        ++parsed->count;
    }
    return true;
}

static int find_child(uint32_t parent, const char *name) {
    for (uint32_t i = 1; i < LARATIVA_TMPFS_MAX_NODES; ++i) {
        if (!g_nodes[i].active || g_nodes[i].parent_index != parent) continue;
        uint32_t j = 0;
        while (j <= LARATIVA_FS_NAME_MAX && g_nodes[i].name[j] == name[j]) {
            if (!name[j]) return (int)i;
            ++j;
        }
    }
    return -1;
}

static int resolve_parts(const parsed_path_t *parsed, uint32_t component_count) {
    uint32_t current = 0;
    for (uint32_t part = 0; part < component_count; ++part) {
        if (g_nodes[current].type != TMPFS_NODE_DIRECTORY) return -1;
        int next = find_child(current, parsed->component[part]);
        if (next < 0) return -1;
        current = (uint32_t)next;
    }
    return (int)current;
}

static bool resolve(const char *path, int *out_index) {
    parsed_path_t parsed;
    if (!g_initialized || !out_index || !parse_path(path, &parsed)) return false;
    int index = resolve_parts(&parsed, parsed.count);
    if (index < 0) return false;
    *out_index = index;
    return true;
}

static void fill_entry(uint32_t index, larativa_fs_dirent_t *entry) {
    const tmpfs_node_t *node = &g_nodes[index];
    zero_bytes(entry, sizeof(*entry));
    entry->inode = (uint64_t)index + 1u;
    entry->size = node->size;
    entry->type = node->type == TMPFS_NODE_DIRECTORY
        ? LARATIVA_FS_NODE_DIRECTORY : LARATIVA_FS_NODE_FILE;
    entry->read_only = false;
    for (uint32_t i = 0; i <= LARATIVA_FS_NAME_MAX; ++i) {
        entry->name[i] = node->name[i];
        if (!node->name[i]) break;
    }
}

bool larativa_tmpfs_init(void) {
    zero_bytes(g_nodes, sizeof(g_nodes));
    g_nodes[0].active = true;
    g_nodes[0].type = TMPFS_NODE_DIRECTORY;
    g_nodes[0].parent_index = 0;
    g_nodes[0].name[0] = '/';
    g_nodes[0].name[1] = '\0';
    g_initialized = true;
    larativa_serial_write("[TMPFS] Volatile in-memory filesystem initialized; data is lost at shutdown.\n");
    return true;
}

bool larativa_tmpfs_stat(const char *path, larativa_fs_dirent_t *out_entry) {
    int index;
    if (!out_entry || !resolve(path, &index)) return false;
    fill_entry((uint32_t)index, out_entry);
    return true;
}

bool larativa_tmpfs_list(const char *path, larativa_fs_dirent_t *entries,
                         uint32_t capacity, uint32_t *out_count) {
    int directory;
    if (!out_count || (!entries && capacity != 0u) || !resolve(path, &directory) ||
        g_nodes[directory].type != TMPFS_NODE_DIRECTORY) return false;
    *out_count = 0;
    for (uint32_t i = 1; i < LARATIVA_TMPFS_MAX_NODES && *out_count < capacity; ++i) {
        if (g_nodes[i].active && g_nodes[i].parent_index == (uint32_t)directory)
            fill_entry(i, &entries[(*out_count)++]);
    }
    return true;
}

bool larativa_tmpfs_read(const char *path, uint64_t offset, void *buffer,
                         uint64_t length, uint64_t *out_read) {
    int index;
    if (out_read) *out_read = 0;
    if ((!buffer && length != 0u) || !resolve(path, &index) ||
        g_nodes[index].type != TMPFS_NODE_FILE || offset > g_nodes[index].size) return false;
    uint64_t available = g_nodes[index].size - offset;
    uint64_t amount = length < available ? length : available;
    if (amount != 0u) copy_bytes(buffer, (const void *)(uintptr_t)(g_nodes[index].data_physical + offset), amount);
    if (out_read) *out_read = amount;
    return true;
}

static int free_node_index(void) {
    for (uint32_t i = 1; i < LARATIVA_TMPFS_MAX_NODES; ++i)
        if (!g_nodes[i].active) return (int)i;
    return -1;
}

static bool create_node(const char *path, uint8_t type) {
    parsed_path_t parsed;
    if (!g_initialized || !parse_path(path, &parsed) || parsed.count == 0u) return false;
    int parent = resolve_parts(&parsed, parsed.count - 1u);
    if (parent < 0 || g_nodes[parent].type != TMPFS_NODE_DIRECTORY ||
        find_child((uint32_t)parent, parsed.component[parsed.count - 1u]) >= 0) return false;
    int index = free_node_index();
    if (index < 0) return false;
    tmpfs_node_t *node = &g_nodes[index];
    zero_bytes(node, sizeof(*node));
    node->active = true;
    node->type = type;
    node->parent_index = (uint32_t)parent;
    uint32_t i = 0;
    while (i <= LARATIVA_FS_NAME_MAX && parsed.component[parsed.count - 1u][i]) {
        node->name[i] = parsed.component[parsed.count - 1u][i];
        ++i;
    }
    node->name[i] = '\0';
    return true;
}

bool larativa_tmpfs_create(const char *path) {
    return create_node(path, TMPFS_NODE_FILE);
}

bool larativa_tmpfs_mkdir(const char *path) {
    return create_node(path, TMPFS_NODE_DIRECTORY);
}

static bool ensure_capacity(tmpfs_node_t *node, uint64_t required) {
    if (required <= node->capacity) return true;
    if (required > LARATIVA_TMPFS_MAX_FILE_BYTES) return false;
    uint64_t pages = (required + TMPFS_PAGE_SIZE - 1u) / TMPFS_PAGE_SIZE;
    uint64_t new_phys = larativa_phys_alloc_pages(pages, 1, "tmpfs-file-data", false);
    if (!new_phys) return false;
    uint64_t new_capacity = pages * TMPFS_PAGE_SIZE;
    zero_bytes((void *)(uintptr_t)new_phys, new_capacity);
    if (node->data_physical && node->size)
        copy_bytes((void *)(uintptr_t)new_phys, (const void *)(uintptr_t)node->data_physical, node->size);
    if (node->data_physical && node->capacity) {
        uint64_t old_pages = node->capacity / TMPFS_PAGE_SIZE;
        zero_bytes((void *)(uintptr_t)node->data_physical, node->capacity);
        (void)larativa_phys_free_pages(node->data_physical, old_pages);
    }
    node->data_physical = new_phys;
    node->capacity = new_capacity;
    return true;
}

bool larativa_tmpfs_write(const char *path, uint64_t offset,
                          const void *buffer, uint64_t length, uint64_t *out_written) {
    int index;
    if (out_written) *out_written = 0;
    if ((!buffer && length != 0u) || !resolve(path, &index) ||
        g_nodes[index].type != TMPFS_NODE_FILE || offset > UINT64_MAX - length) return false;
    if (length == 0u) return true;
    uint64_t end = offset + length;
    if (end > LARATIVA_TMPFS_MAX_FILE_BYTES || !ensure_capacity(&g_nodes[index], end)) return false;
    tmpfs_node_t *node = &g_nodes[index];
    if (offset > node->size)
        zero_bytes((void *)(uintptr_t)(node->data_physical + node->size), offset - node->size);
    if (length) copy_bytes((void *)(uintptr_t)(node->data_physical + offset), buffer, length);
    if (end > node->size) node->size = end;
    if (out_written) *out_written = length;
    return true;
}

bool larativa_tmpfs_unlink(const char *path) {
    parsed_path_t parsed;
    if (!g_initialized || !parse_path(path, &parsed) || parsed.count == 0u) return false;
    int index = resolve_parts(&parsed, parsed.count);
    if (index <= 0) return false;
    tmpfs_node_t *node = &g_nodes[index];
    if (node->type == TMPFS_NODE_DIRECTORY) {
        for (uint32_t i = 1; i < LARATIVA_TMPFS_MAX_NODES; ++i)
            if (g_nodes[i].active && g_nodes[i].parent_index == (uint32_t)index) return false;
    }
    if (node->data_physical && node->capacity) {
        uint64_t pages = node->capacity / TMPFS_PAGE_SIZE;
        zero_bytes((void *)(uintptr_t)node->data_physical, node->capacity);
        if (!larativa_phys_free_pages(node->data_physical, pages)) return false;
    }
    zero_bytes(node, sizeof(*node));
    return true;
}

void larativa_tmpfs_dump_info(void) {
    uint32_t active = 0;
    uint64_t bytes = 0;
    for (uint32_t i = 0; i < LARATIVA_TMPFS_MAX_NODES; ++i) {
        if (!g_nodes[i].active) continue;
        ++active;
        bytes += g_nodes[i].size;
    }
    larativa_serial_write("\n[TMPFS] Runtime filesystem\n  Initialized: ");
    larativa_serial_write(g_initialized ? "yes" : "no");
    larativa_serial_write("\n  Active nodes: "); larativa_serial_write_u64(active);
    larativa_serial_write("\n  File bytes: "); larativa_serial_write_u64(bytes);
    larativa_serial_write("\n  Maximum file size: "); larativa_serial_write_u64(LARATIVA_TMPFS_MAX_FILE_BYTES);
    larativa_serial_write(" bytes\n  Persistence: volatile (RAM only)\n");
}
