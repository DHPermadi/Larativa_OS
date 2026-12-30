#include "vfs.h"
#include "larafs.h"
#include "tmpfs.h"
#include "../include/larativa_kernel.h"

static bool g_initialized;
static bool g_persistent_root;
static larativa_fs_dirent_t g_root_disk_entries[LARATIVA_LARAFS_MAX_INODES];

static void copy_dirent(larativa_fs_dirent_t *destination, const larativa_fs_dirent_t *source) {
    destination->inode = source->inode;
    destination->size = source->size;
    destination->type = source->type;
    destination->read_only = source->read_only;
    for (uint32_t i = 0; i <= LARATIVA_FS_NAME_MAX; ++i) {
        destination->name[i] = source->name[i];
        if (!source->name[i]) break;
    }
}

static bool is_tmp_path(const char *path, const char **out_relative) {
    if (!path || !out_relative) return false;
    if (path[0] != '/' || path[1] != 't' || path[2] != 'm' || path[3] != 'p') return false;
    if (path[4] != '\0' && path[4] != '/') return false;
    *out_relative = path[4] ? path + 4 : "/";
    return true;
}

static void set_synthetic_entry(larativa_fs_dirent_t *entry, const char *name,
                                uint64_t inode, bool read_only) {
    entry->inode = inode;
    entry->size = 0;
    entry->type = LARATIVA_FS_NODE_DIRECTORY;
    entry->read_only = read_only;
    uint32_t i = 0;
    while (i < LARATIVA_FS_NAME_MAX && name[i]) { entry->name[i] = name[i]; ++i; }
    entry->name[i] = '\0';
}

bool larativa_vfs_init(bool persistent_root_available) {
    g_initialized = false;
    /* The service manager starts tmpfs before bringing the VFS namespace online. */
    g_persistent_root = persistent_root_available && larativa_larafs_is_mounted();
    g_initialized = true;
    larativa_serial_write("[VFS] Namespace online; /tmp is writable RAM, persistent root is ");
    larativa_serial_write(g_persistent_root
        ? (larativa_larafs_is_read_only() ? "mounted read-only.\n" : "mounted with bounded in-place writes.\n")
        : "not mounted; RAM services remain available.\n");
    return true;
}

bool larativa_vfs_stat(const char *path, larativa_fs_dirent_t *out_entry) {
    if (!g_initialized || !path || !out_entry) return false;
    const char *relative = NULL;
    if (is_tmp_path(path, &relative)) {
        if (!larativa_tmpfs_stat(relative, out_entry)) return false;
        if (path[4] == '\0') {
            for (uint32_t i = 0; i < sizeof("tmp"); ++i) out_entry->name[i] = "tmp"[i];
        }
        return true;
    }
    if (path[0] == '/' && path[1] == '\0') {
        set_synthetic_entry(out_entry, "/", 1u, !g_persistent_root || larativa_larafs_is_read_only());
        return true;
    }
    if (!g_persistent_root) return false;
    return larativa_larafs_stat(path, out_entry);
}

bool larativa_vfs_list(const char *path, larativa_fs_dirent_t *entries,
                       uint32_t capacity, uint32_t *out_count) {
    if (!g_initialized || !path || !out_count || (!entries && capacity != 0u)) return false;
    const char *relative = NULL;
    if (is_tmp_path(path, &relative)) return larativa_tmpfs_list(relative, entries, capacity, out_count);

    if (path[0] == '/' && path[1] == '\0') {
        uint32_t used = 0;
        if (capacity != 0u) set_synthetic_entry(&entries[used++], "tmp", 2u, false);
        if (g_persistent_root && used < capacity) {
            uint32_t disk_count = 0;
            if (!larativa_larafs_list("/", g_root_disk_entries, LARATIVA_LARAFS_MAX_INODES, &disk_count)) return false;
            for (uint32_t i = 0; i < disk_count && used < capacity; ++i) {
                if (g_root_disk_entries[i].name[0] == 't' && g_root_disk_entries[i].name[1] == 'm' &&
                    g_root_disk_entries[i].name[2] == 'p' && g_root_disk_entries[i].name[3] == '\0') continue;
                copy_dirent(&entries[used++], &g_root_disk_entries[i]);
            }
        }
        *out_count = used;
        return true;
    }
    if (!g_persistent_root) return false;
    return larativa_larafs_list(path, entries, capacity, out_count);
}

bool larativa_vfs_read(const char *path, uint64_t offset, void *buffer,
                       uint64_t length, uint64_t *out_read) {
    if (!g_initialized || !path) return false;
    const char *relative = NULL;
    if (is_tmp_path(path, &relative))
        return larativa_tmpfs_read(relative, offset, buffer, length, out_read);
    if (!g_persistent_root) return false;
    return larativa_larafs_read(path, offset, buffer, length, out_read);
}

bool larativa_vfs_create(const char *path) {
    const char *relative = NULL;
    return g_initialized && is_tmp_path(path, &relative) && larativa_tmpfs_create(relative);
}

bool larativa_vfs_mkdir(const char *path) {
    const char *relative = NULL;
    return g_initialized && is_tmp_path(path, &relative) && larativa_tmpfs_mkdir(relative);
}

bool larativa_vfs_write(const char *path, uint64_t offset,
                        const void *buffer, uint64_t length, uint64_t *out_written) {
    const char *relative = NULL;
    if (!g_initialized || !path) return false;
    if (is_tmp_path(path, &relative))
        return larativa_tmpfs_write(relative, offset, buffer, length, out_written);
    if (!g_persistent_root) return false;
    return larativa_larafs_write(path, offset, buffer, length, out_written);
}

bool larativa_vfs_unlink(const char *path) {
    const char *relative = NULL;
    return g_initialized && is_tmp_path(path, &relative) && larativa_tmpfs_unlink(relative);
}

void larativa_vfs_dump_info(void) {
    larativa_serial_write("\n[VFS] Virtual filesystem namespace\n");
    larativa_serial_write("  Initialized: "); larativa_serial_write(g_initialized ? "yes\n" : "no\n");
    larativa_serial_write("  Persistent root: ");
    larativa_serial_write(!g_persistent_root ? "unavailable\n" :
        (larativa_larafs_is_read_only() ? "LARAFS read-only\n" : "LARAFS in-place writes enabled\n"));
    larativa_serial_write("  Writable mount: /tmp (tmpfs) plus existing persistent files when explicitly enabled\n");
    larativa_serial_write("  Persistent create/resize/delete: disabled (LARAFS v1 has fixed extents)\n");
}
