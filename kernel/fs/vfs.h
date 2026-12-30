#ifndef LARATIVA_VFS_H
#define LARATIVA_VFS_H

#include <stdbool.h>
#include <stdint.h>
#include "fs_types.h"

bool larativa_vfs_init(bool persistent_root_available);
bool larativa_vfs_stat(const char *path, larativa_fs_dirent_t *out_entry);
bool larativa_vfs_list(const char *path, larativa_fs_dirent_t *entries,
                       uint32_t capacity, uint32_t *out_count);
bool larativa_vfs_read(const char *path, uint64_t offset, void *buffer,
                       uint64_t length, uint64_t *out_read);
bool larativa_vfs_create(const char *path);
bool larativa_vfs_mkdir(const char *path);
bool larativa_vfs_write(const char *path, uint64_t offset,
                        const void *buffer, uint64_t length, uint64_t *out_written);
bool larativa_vfs_unlink(const char *path);
void larativa_vfs_dump_info(void);

#endif
