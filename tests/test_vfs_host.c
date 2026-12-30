#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../kernel/fs/vfs.h"
#include "../kernel/fs/tmpfs.h"

uint64_t larativa_phys_alloc_pages(uint64_t pages, uint64_t alignment, const char *tag, bool persistent) {
    (void)alignment; (void)tag; (void)persistent;
    return (uint64_t)(uintptr_t)calloc((size_t)pages, 4096u);
}
bool larativa_phys_free_pages(uint64_t physical, uint64_t pages) {
    (void)pages; free((void *)(uintptr_t)physical); return true;
}
void larativa_serial_write(const char *s) { (void)s; }
void larativa_serial_write_u64(uint64_t value) { (void)value; }

bool larativa_larafs_is_mounted(void) { return false; }
bool larativa_larafs_is_read_only(void) { return true; }
bool larativa_larafs_write(const char *path, uint64_t offset, const void *buffer, uint64_t length, uint64_t *written) {
    (void)path; (void)offset; (void)buffer; (void)length; if (written) *written = 0; return false;
}
bool larativa_larafs_stat(const char *path, larativa_fs_dirent_t *entry) { (void)path; (void)entry; return false; }
bool larativa_larafs_list(const char *path, larativa_fs_dirent_t *entries, uint32_t capacity, uint32_t *count) {
    (void)path; (void)entries; (void)capacity; if (count) *count = 0; return false;
}
bool larativa_larafs_read(const char *path, uint64_t offset, void *buffer, uint64_t length, uint64_t *read) {
    (void)path; (void)offset; (void)buffer; (void)length; if (read) *read = 0; return false;
}

int main(void) {
    larativa_fs_dirent_t entries[8]; uint32_t count = 0; uint64_t written = 0, read = 0;
    if (!larativa_tmpfs_init()) return 1;
    if (!larativa_vfs_init(false)) return 2;
    if (!larativa_vfs_mkdir("/tmp/config") || !larativa_vfs_create("/tmp/config/system.ini")) return 3;
    const char payload[] = "theme=dark\n";
    if (!larativa_vfs_write("/tmp/config/system.ini", 0, payload, sizeof(payload), &written) || written != sizeof(payload)) return 4;
    char out[64] = {0};
    if (!larativa_vfs_read("/tmp/config/system.ini", 0, out, sizeof(out), &read) ||
        read != sizeof(payload) || memcmp(out, payload, sizeof(payload)) != 0) return 5;
    if (!larativa_vfs_list("/", entries, 8, &count) || count != 1u || strcmp(entries[0].name, "tmp") != 0) return 6;
    if (!larativa_vfs_stat("/tmp", &entries[0]) || strcmp(entries[0].name, "tmp") != 0) return 7;
    if (larativa_vfs_create("/etc/should-not-write") || larativa_vfs_write("/etc/config", 0, payload, sizeof(payload), &written)) return 8;
    puts("PASS: VFS /tmp routing, root mount listing, RAM CRUD and persistent-path write denial");
    return 0;
}
