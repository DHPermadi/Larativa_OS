#include "elf_vfs.h"
#include "process.h"
#include "../fs/vfs.h"
#include "../fs/fs_types.h"
#include "../mm/memory.h"
#include "../include/larativa_kernel.h"

#define ELF_VFS_PAGE_SIZE 4096ULL

static void zero_bytes(void *memory, uint64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)memory;
    for (uint64_t i = 0; i < length; ++i) bytes[i] = 0;
}

static bool valid_vfs_path(const char *path) {
    if (!path || path[0] != '/') return false;
    for (uint32_t i = 1; i <= LARATIVA_FS_PATH_MAX; ++i) {
        if (path[i] == '\0') return i > 1u;
    }
    return false;
}

static void log_elf_vfs_failure(const char *reason) {
    larativa_serial_write("[ELF-VFS-FAIL] ");
    larativa_serial_write(reason ? reason : "unspecified VFS ELF load failure");
    larativa_serial_write("\n");
}

uint32_t larativa_process_spawn_elf_from_vfs(const char *path, const char *name) {
    larativa_fs_dirent_t entry;
    larativa_fs_dirent_t verify_entry;
    uint64_t image_physical = 0;
    uint64_t image_pages = 0;
    uint64_t image_bytes = 0;
    uint64_t bytes_read = 0;
    uint32_t task_id = UINT32_MAX;
    const char *failure_reason = NULL;

    if (!valid_vfs_path(path)) {
        failure_reason = "invalid or overlong VFS path";
        goto cleanup;
    }
    if (!larativa_vfs_stat(path, &entry)) {
        failure_reason = "file does not exist or is not reachable in VFS";
        goto cleanup;
    }
    if (entry.type != LARATIVA_FS_NODE_FILE) {
        failure_reason = "VFS path is not a regular file";
        goto cleanup;
    }
    if (entry.size == 0u) {
        failure_reason = "VFS file is empty";
        goto cleanup;
    }
    if (entry.size > LARATIVA_ELF_VFS_MAX_FILE_SIZE) {
        failure_reason = "VFS ELF file exceeds the 1 MiB execution limit";
        goto cleanup;
    }

    image_bytes = entry.size;
    image_pages = (image_bytes / ELF_VFS_PAGE_SIZE) +
                  ((image_bytes % ELF_VFS_PAGE_SIZE) != 0u ? 1u : 0u);
    if (image_pages == 0u || image_pages > (LARATIVA_ELF_VFS_MAX_FILE_SIZE / ELF_VFS_PAGE_SIZE)) {
        failure_reason = "VFS ELF page count is outside the bounded buffer limit";
        goto cleanup;
    }

    image_physical = larativa_phys_alloc_pages(image_pages, 1u, "elf-vfs-file-buffer", false);
    if (!image_physical) {
        failure_reason = "could not allocate the bounded kernel ELF file buffer";
        goto cleanup;
    }
    zero_bytes((void *)(uintptr_t)image_physical, image_pages * ELF_VFS_PAGE_SIZE);

    /* The VFS read is deliberately all-or-nothing here: a short successful read
       means the file changed or its backing extent is truncated. Never parse a
       partial image. */
    if (!larativa_vfs_read(path, 0u, (void *)(uintptr_t)image_physical,
                           image_bytes, &bytes_read)) {
        failure_reason = "VFS read failed before the complete ELF file was buffered";
        goto cleanup;
    }
    if (bytes_read != image_bytes) {
        failure_reason = "VFS returned a truncated/short ELF file read";
        goto cleanup;
    }

    /* Reject a path replacement or size change between stat and read. */
    if (!larativa_vfs_stat(path, &verify_entry) ||
        verify_entry.type != LARATIVA_FS_NODE_FILE ||
        verify_entry.inode != entry.inode || verify_entry.size != image_bytes) {
        failure_reason = "VFS file identity or size changed while buffering ELF";
        goto cleanup;
    }

    /* Parsing only starts after every advertised byte is in kernel-owned memory. */
    task_id = larativa_process_spawn_elf((const void *)(uintptr_t)image_physical,
                                         image_bytes, name ? name : "vfs-elf-process");
    if (task_id == UINT32_MAX)
        failure_reason = "complete VFS file was rejected by the static ELF64 loader";

cleanup:
    if (image_physical != 0u) {
        if (!larativa_phys_free_pages(image_physical, image_pages)) {
            larativa_serial_write("[ELF-VFS-FAULT] Could not release temporary ELF file buffer; allocation retained for diagnosis.\n");
        } else if (task_id != UINT32_MAX) {
            larativa_serial_write("[ELF-VFS] Temporary file buffer released after process image ownership transfer.\n");
        }
    }
    if (task_id == UINT32_MAX && failure_reason) log_elf_vfs_failure(failure_reason);
    return task_id;
}
