#ifndef LARATIVA_PROCESS_ELF_VFS_H
#define LARATIVA_PROCESS_ELF_VFS_H

#include <stdint.h>

/* A deliberately smaller VFS execution limit than the parser's absolute cap. */
#define LARATIVA_ELF_VFS_MAX_FILE_SIZE (1024ULL * 1024ULL)

/* Reads a complete regular VFS file into transient kernel pages, then invokes
 * the existing static-PIC ELF loader. The temporary file buffer is released
 * before this function returns on every normal success/failure path. */
uint32_t larativa_process_spawn_elf_from_vfs(const char *path, const char *name);

#endif
