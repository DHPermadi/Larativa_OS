#ifndef LARATIVA_TMPFS_H
#define LARATIVA_TMPFS_H

#include <stdbool.h>
#include <stdint.h>
#include "fs_types.h"

#define LARATIVA_TMPFS_MAX_NODES 128u
#define LARATIVA_TMPFS_MAX_FILE_BYTES (1024ULL * 1024ULL)

bool larativa_tmpfs_init(void);
bool larativa_tmpfs_stat(const char *path, larativa_fs_dirent_t *out_entry);
bool larativa_tmpfs_list(const char *path, larativa_fs_dirent_t *entries,
                         uint32_t capacity, uint32_t *out_count);
bool larativa_tmpfs_read(const char *path, uint64_t offset, void *buffer,
                         uint64_t length, uint64_t *out_read);
bool larativa_tmpfs_create(const char *path);
bool larativa_tmpfs_mkdir(const char *path);
bool larativa_tmpfs_write(const char *path, uint64_t offset,
                          const void *buffer, uint64_t length, uint64_t *out_written);
bool larativa_tmpfs_unlink(const char *path);
void larativa_tmpfs_dump_info(void);

#endif
