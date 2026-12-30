#ifndef LARATIVA_LARAFS_H
#define LARATIVA_LARAFS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "fs_types.h"

#define LARATIVA_LARAFS_BLOCK_SIZE 4096u
#define LARATIVA_LARAFS_SUPERBLOCK_OFFSET 4096ULL
#define LARATIVA_LARAFS_MAX_INODES 256u

bool larativa_larafs_mount(void);
bool larativa_larafs_is_mounted(void);
bool larativa_larafs_stat(const char *path, larativa_fs_dirent_t *out_entry);
bool larativa_larafs_list(const char *path, larativa_fs_dirent_t *entries,
                          uint32_t capacity, uint32_t *out_count);
bool larativa_larafs_read(const char *path, uint64_t offset, void *buffer,
                          uint64_t length, uint64_t *out_read);
/* Existing-file in-place writes only; requires explicit block-device write opt-in. */
bool larativa_larafs_write(const char *path, uint64_t offset, const void *buffer,
                           uint64_t length, uint64_t *out_written);
bool larativa_larafs_is_read_only(void);
void larativa_larafs_dump_info(void);

#endif
