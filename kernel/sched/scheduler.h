#ifndef LARATIVA_SCHEDULER_H
#define LARATIVA_SCHEDULER_H

#include <stdbool.h>
#include <stdint.h>
#include "../include/larativa_kernel.h"
#include "../mm/memory.h"

#define LARATIVA_TASK_NAME_MAX 24u

typedef void (LARATIVA_MS_ABI *larativa_task_entry_t)(void *argument);

typedef struct {
    uint32_t sender;
    uint32_t type;
    uint64_t value;
} larativa_ipc_message_t;

typedef struct {
    uint32_t task_id;
    bool running;
    bool user_mode;
    char name[LARATIVA_TASK_NAME_MAX];
    larativa_guarded_stack_t kernel_stack;
} larativa_scheduler_task_snapshot_t;

typedef struct {
    uint64_t ticks;
    uint64_t context_switches;
    uint32_t task_count;
    uint32_t current_task_id;
    uint64_t worker_a_iterations;
    uint64_t worker_b_iterations;
    bool ipc_self_test_passed;
} larativa_scheduler_stats_t;

bool larativa_scheduler_init(void);
bool larativa_scheduler_prepare_demo_tasks(void);
uint32_t larativa_scheduler_create_task(const char *name,
                                        larativa_task_entry_t entry,
                                        void *argument,
                                        uint64_t stack_pages);
uint32_t larativa_scheduler_create_user_task(const char *name, uint64_t address_space_root,
                                             uint64_t entry_point, uint64_t user_stack_base,
                                             uint64_t user_stack_top);
uint32_t larativa_scheduler_current_task_id(void);
/* Lock-free, read-only snapshots for the single-core interrupt fault path. */
bool larativa_scheduler_get_current_task_snapshot(larativa_scheduler_task_snapshot_t *out_snapshot);
bool larativa_scheduler_get_task_stack_snapshot(uint32_t task_id,
                                                larativa_guarded_stack_t *out_stack);
/* Counts boot-created user/dead tasks below an exclusive task ID whose scheduler resources are not fully reaped. */
uint32_t larativa_scheduler_count_unreaped_boot_tasks_before(uint32_t exclusive_task_id);
larativa_interrupt_frame_t *larativa_scheduler_exit_current_from_interrupt(larativa_interrupt_frame_t *frame);
void larativa_scheduler_start(void) LARATIVA_NORETURN;
larativa_interrupt_frame_t *larativa_scheduler_on_timer(larativa_interrupt_frame_t *frame);
larativa_interrupt_frame_t *larativa_scheduler_yield_from_interrupt(larativa_interrupt_frame_t *frame);
void larativa_scheduler_task_exit(void) LARATIVA_NORETURN;
void larativa_scheduler_yield(void);
/* Reclaim DEAD task resources only from the bootstrap/idle kernel stack. */
void larativa_scheduler_reap_dead_tasks(void);
/* Block current non-idle task; caller must disable IRQs while checking wait condition. */
void larativa_scheduler_block_current(void);
bool larativa_scheduler_wake_task(uint32_t task_id);
bool larativa_ipc_send(uint32_t destination_task,
                       uint32_t type,
                       uint64_t value);
bool larativa_ipc_receive(larativa_ipc_message_t *out_message);
void larativa_scheduler_get_stats(larativa_scheduler_stats_t *out_stats);

#endif
