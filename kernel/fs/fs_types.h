#ifndef LARATIVA_FS_TYPES_H
#define LARATIVA_FS_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#define LARATIVA_FS_NAME_MAX 63u
#define LARATIVA_FS_PATH_MAX 255u

typedef enum {
    LARATIVA_FS_NODE_FILE = 1,
    LARATIVA_FS_NODE_DIRECTORY = 2
} larativa_fs_node_type_t;

typedef struct {
    uint64_t inode;
    uint64_t size;
    larativa_fs_node_type_t type;
    bool read_only;
    char name[LARATIVA_FS_NAME_MAX + 1u];
} larativa_fs_dirent_t;

#endif
