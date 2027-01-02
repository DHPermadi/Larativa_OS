#ifndef LARATIVA_PROCESS_H
#define LARATIVA_PROCESS_H
#include <stdbool.h>
#include <stdint.h>
#include "../include/larativa_kernel.h"
bool larativa_process_create_demo_tasks(void);
/* Loads a bounded static PIC ELF64 ET_DYN image without dynamic linking from kernel-readable memory. */
uint32_t larativa_process_spawn_elf(const void *image, uint64_t image_size, const char *name);
uint32_t larativa_process_spawn_elf_from_vfs(const char *path, const char *name);
#if defined(LARATIVA_MEMORY_BOUNDARY_TEST) || defined(LARATIVA_ROOM_ISOLATION_TEST)
uint32_t larativa_process_spawn_memory_test_image(const uint8_t *image,
                                                   uint64_t image_size,
                                                   const char *name,
                                                   uint64_t patch_offset,
                                                   uint64_t patch_value,
                                                   uint64_t private_page_offset);
#endif
uint32_t larativa_process_spawn_demo_task(const char *name);
bool larativa_process_reap_task(uint32_t task_id, uint64_t address_space_root);
void larativa_process_reap_orphaned(void);
bool larativa_process_task_active(uint32_t task_id);
#ifdef LARATIVA_ROOM_ISOLATION_TEST
uint32_t larativa_process_spawn_room_reuse_scrub_image(
    const uint8_t *image, uint64_t image_size, const char *name, bool reuse,
    const uint64_t *reuse_frames, uint64_t *out_frames);
bool larativa_process_task_get_root(uint32_t task_id, uint64_t *out_root);
bool larativa_process_task_mapping_absent(uint32_t task_id, uint64_t address);
#endif
uint64_t larativa_process_reaped_count(void);
#ifdef LARATIVA_ENABLE_PROCESS_REAPER_STRESS
void LARATIVA_MS_ABI larativa_process_reaper_stress_task(void *argument);
#endif
#endif
