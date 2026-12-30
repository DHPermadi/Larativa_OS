#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

int main(void) {
    if (!larativa_tmpfs_init()) return 1;
    if (!larativa_tmpfs_mkdir("/docs") || !larativa_tmpfs_create("/docs/note.txt")) return 2;
    const char text[] = "volatile file data"; uint64_t written = 0, read = 0;
    if (!larativa_tmpfs_write("/docs/note.txt", 0, text, sizeof(text), &written) || written != sizeof(text)) return 3;
    char buffer[64] = {0};
    if (!larativa_tmpfs_read("/docs/note.txt", 0, buffer, sizeof(buffer), &read) ||
        read != sizeof(text) || memcmp(buffer, text, sizeof(text)) != 0) return 4;
    larativa_fs_dirent_t entries[4]; uint32_t count = 0;
    if (!larativa_tmpfs_list("/docs", entries, 4, &count) || count != 1u) return 5;
    if (larativa_tmpfs_unlink("/docs")) return 6; /* Non-empty directory must remain. */
    if (!larativa_tmpfs_unlink("/docs/note.txt") || !larativa_tmpfs_unlink("/docs")) return 7;
    if (larativa_tmpfs_stat("/docs", &entries[0])) return 8;
    puts("PASS: tmpfs create, mkdir, write, read, list, non-empty-directory guard and unlink");
    return 0;
}
