#include "scheduler.h"
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/cpu.h"
#include "../mm/memory.h"
#include "../process/process.h"

#define LARATIVA_MAX_TASKS 32u
#define LARATIVA_MAILBOX_CAPACITY 8u
#define LARATIVA_TASK_BOOTSTRAP_ID 0u
#define LARATIVA_TASK_RFLAGS 0x002ULL /* Enter task with IF clear; workers enable interrupts explicitly. */
#define LARATIVA_TASK_CODE_SELECTOR 0x08ULL
#define LARATIVA_TASK_DATA_SELECTOR 0x10ULL
#define LARATIVA_TASK_STACK_RESERVE 40ULL
#define LARATIVA_M8_4_MIN_CONTEXT_SWITCHES 8192ULL
#define LARATIVA_RFLAGS_FIXED_BIT (1ULL << 1)
#define LARATIVA_RFLAGS_IOPL_MASK (3ULL << 12)
#define LARATIVA_RFLAGS_NT (1ULL << 14)
#define LARATIVA_RFLAGS_VM (1ULL << 17)
#define LARATIVA_RETURN_TRAP 0u
#define LARATIVA_IPC_TEST_TYPE 0x4C415241u
#define LARATIVA_IPC_TEST_VALUE 0x4D34495043544553ULL

typedef enum {
    TASK_UNUSED = 0,
    TASK_READY,
    TASK_RUNNING,
    TASK_BLOCKED,
    TASK_DEAD,
    TASK_REAPING
} task_state_t;

typedef struct {
    larativa_ipc_message_t messages[LARATIVA_MAILBOX_CAPACITY];
    uint8_t head;
    uint8_t count;
} task_mailbox_t;

typedef struct {
    uint32_t id;
    task_state_t state;
    char name[LARATIVA_TASK_NAME_MAX];
    larativa_task_entry_t entry;
    void *argument;
    larativa_interrupt_frame_t *saved_frame;
    larativa_guarded_stack_t stack;
    uint64_t address_space_root;
    uint64_t user_stack_base;
    uint64_t user_stack_top;
    bool user_mode;
    bool resources_reaped;
    task_mailbox_t mailbox;
} larativa_task_record_t;

static larativa_task_record_t g_task_records[LARATIVA_MAX_TASKS];
static uint32_t g_task_count;
static uint32_t g_current_task;
static uint64_t g_kernel_address_space;
static bool g_scheduler_initialized;
static bool g_scheduler_active;
static volatile uint64_t g_ticks;
static volatile uint64_t g_context_switches;
static volatile uint64_t g_worker_a_iterations;
static volatile uint64_t g_worker_b_iterations;
static volatile bool g_ipc_self_test_passed;
static uint32_t g_switch_trace_count;
static volatile uint64_t g_user_context_switches;
static volatile bool g_user_preemption_marker_reported;
static volatile bool g_runtime_self_test_reported;

void LARATIVA_MS_ABI larativa_task_trampoline(uint64_t task_id);

static bool is_canonical_address(uint64_t address) {
    uint64_t upper = address >> 48;
    return ((address >> 47) & 1ULL) ? upper == 0xFFFFULL : upper == 0;
}

static bool task_frame_is_within_stack(const larativa_task_record_t *task,
                                       const larativa_interrupt_frame_t *frame) {
    if (!task || !frame || !task->stack.active) return false;
    uint64_t frame_address = (uint64_t)(uintptr_t)frame;
    uint64_t frame_end = frame_address + sizeof(*frame);

    if (task->stack.stack_top <= task->stack.stack_base ||
        (task->stack.stack_top - task->stack.stack_base) < 2048ULL ||
        (task->stack.stack_top & 0xFULL) != 0 ||
        (frame_address & 0x7ULL) != 0 ||
        frame_end < frame_address ||
        task->stack.stack_top < 40ULL) return false;

    /* Check bounds before dereferencing the candidate frame pointer. A CPL3
       interrupt switches to TSS.RSP0 and the complete saved frame may end at
       stack_top. Same-CPL kernel task frames retain the synthetic reserve. */
    if (frame_address < task->stack.stack_base) return false;
    if (task->user_mode) {
        if (frame_end > task->stack.stack_top) return false;
        /*
         * Do not validate user RIP/RSP/RFLAGS here. They are user-controlled
         * machine state: an invalid instruction pointer, unmapped stack, or
         * deliberately clobbered RSP must fault/behave at CPL3, not cause the
         * scheduler to reject a valid kernel-stack interrupt frame and halt.
         * Only the privilege selectors are kernel-owned invariants. The IDT
         * fault path terminates the process for user exceptions.
         */
        if (frame->cs != 0x23ULL || frame->ss != 0x1BULL) return false;
    } else {
        if (task->stack.stack_top < LARATIVA_TASK_STACK_RESERVE ||
            frame_end > task->stack.stack_top - LARATIVA_TASK_STACK_RESERVE) return false;
        /* Kernel-owned context fields must be canonical and privilege-safe. */
        if ((frame->rflags & LARATIVA_RFLAGS_FIXED_BIT) == 0 ||
            (frame->rflags & (LARATIVA_RFLAGS_IOPL_MASK |
                              LARATIVA_RFLAGS_NT |
                              LARATIVA_RFLAGS_VM)) != 0 ||
            !is_canonical_address(frame->rip) || !is_canonical_address(frame->rsp) ||
            frame->cs != LARATIVA_TASK_CODE_SELECTOR ||
            frame->ss != LARATIVA_TASK_DATA_SELECTOR ||
            frame->rsp < task->stack.stack_base ||
            frame->rsp > task->stack.stack_top - LARATIVA_TASK_STACK_RESERVE) return false;
    }
    return true;
}

static void trace_task_context(const larativa_task_record_t *task) {
    if (!task || !task->saved_frame) return;
    larativa_serial_write("[SCHED-TRACE] Task ");
    larativa_serial_write_u64(task->id);
    larativa_serial_write(" stack_base=");
    larativa_serial_write_hex64(task->stack.stack_base);
    larativa_serial_write(" stack_top=");
    larativa_serial_write_hex64(task->stack.stack_top);
    larativa_serial_write(" saved_frame=");
    larativa_serial_write_hex64((uint64_t)(uintptr_t)task->saved_frame);
    larativa_serial_write(" resume_rsp=");
    larativa_serial_write_hex64(task->saved_frame->rsp);
    larativa_serial_write(" resume_ss=");
    larativa_serial_write_hex64(task->saved_frame->ss);
    larativa_serial_write(" rip=");
    larativa_serial_write_hex64(task->saved_frame->rip);
    larativa_serial_write(" entry=");
    larativa_serial_write_hex64((uint64_t)(uintptr_t)task->entry);
    larativa_serial_write(" rflags=");
    larativa_serial_write_hex64(task->saved_frame->rflags);
    larativa_serial_write("\n");
}

static void copy_task_name(char destination[LARATIVA_TASK_NAME_MAX], const char *source) {
    uint32_t i = 0;
    if (!source) source = "unnamed";
    for (; i + 1u < LARATIVA_TASK_NAME_MAX && source[i] != '\0'; ++i)
        destination[i] = source[i];
    destination[i] = '\0';
}

static larativa_interrupt_frame_t *make_initial_frame(larativa_guarded_stack_t *stack,
                                                       uint32_t task_id) {
    if (!stack || !stack->active || stack->stack_top <= stack->stack_base ||
        (stack->stack_top - stack->stack_base) < 2048ULL)
        return NULL;

    /*
     * IRETQ consumes RIP, CS, RFLAGS, RSP and SS in 64-bit mode. The explicit
     * saved RSP points at one synthetic return address plus the 32-byte Microsoft
     * x64 caller shadow area. Entry therefore observes RSP % 16 == 8.
     */
    if ((stack->stack_top & 0xFULL) != 0) return NULL;

    uint64_t final_rsp = stack->stack_top - 40ULL;
    uint64_t frame_address = final_rsp - sizeof(larativa_interrupt_frame_t);
    if ((final_rsp & 0xFULL) != 8ULL || (frame_address & 0x7ULL) != 0 ||
        frame_address < stack->stack_base) return NULL;

    larativa_interrupt_frame_t *frame = (larativa_interrupt_frame_t *)(uintptr_t)frame_address;
    for (uint32_t i = 0; i < sizeof(*frame); ++i) ((uint8_t *)frame)[i] = 0;

    frame->rcx = task_id; /* First Microsoft x64 argument to task trampoline. */
    frame->vector = 0;
    frame->error_code = 0;
    frame->rip = (uint64_t)(uintptr_t)larativa_task_trampoline;
    frame->cs = LARATIVA_TASK_CODE_SELECTOR;
    frame->rflags = LARATIVA_TASK_RFLAGS;
    frame->rsp = final_rsp;
    frame->ss = LARATIVA_TASK_DATA_SELECTOR;
    *((volatile uint64_t *)(uintptr_t)final_rsp) = LARATIVA_RETURN_TRAP;
    return frame;
}

static larativa_interrupt_frame_t *make_user_initial_frame(larativa_guarded_stack_t *stack,
                                                            uint64_t entry_point,
                                                            uint64_t user_stack_top) {
    if (!stack || !stack->active || !entry_point || !user_stack_top ||
        (stack->stack_top & 0xFULL) != 0 || (user_stack_top & 0xFULL) != 8ULL)
        return NULL;
    uint64_t kernel_rsp = stack->stack_top - LARATIVA_TASK_STACK_RESERVE;
    uint64_t frame_address = kernel_rsp - sizeof(larativa_interrupt_frame_t);
    if ((frame_address & 0x7ULL) != 0 || frame_address < stack->stack_base) return NULL;
    larativa_interrupt_frame_t *frame = (larativa_interrupt_frame_t *)(uintptr_t)frame_address;
    for (uint32_t i = 0; i < sizeof(*frame); ++i) ((uint8_t *)frame)[i] = 0;
    frame->rip = entry_point;
    frame->cs = 0x23ULL;
    frame->rflags = 0x202ULL; /* Fixed bit + IF; user IOPL remains zero. */
    frame->rsp = user_stack_top;
    frame->ss = 0x1BULL;
    return frame;
}

static larativa_interrupt_frame_t *schedule_from_frame(larativa_interrupt_frame_t *frame) {
    if (!frame || !g_scheduler_active || g_task_count == 0) return frame;

    larativa_task_record_t *previous = &g_task_records[g_current_task];
    previous->saved_frame = frame;
    if (previous->state == TASK_RUNNING) previous->state = TASK_READY;

    for (uint32_t step = 1; step <= g_task_count; ++step) {
        uint32_t candidate = (g_current_task + step) % g_task_count;
        larativa_task_record_t *next = &g_task_records[candidate];
        if (next->state != TASK_READY) continue;

        if (candidate != LARATIVA_TASK_BOOTSTRAP_ID &&
            !task_frame_is_within_stack(next, next->saved_frame)) {
            larativa_serial_write("[SCHED-FAULT] Refusing invalid task resume frame.\n");
            larativa_serial_write("[SCHED-FAULT] task="); larativa_serial_write_u64(next->id);
            larativa_serial_write(" frame_ptr=");
            larativa_serial_write_hex64((uint64_t)(uintptr_t)next->saved_frame);
            larativa_serial_write(" stack_base="); larativa_serial_write_hex64(next->stack.stack_base);
            larativa_serial_write(" stack_top="); larativa_serial_write_hex64(next->stack.stack_top);
            larativa_serial_write("\n[SCHED-FAULT] Frame rejected before any frame-field dereference.\n");
            larativa_cli();
            for (;;) larativa_hlt();
        }

        next->state = TASK_RUNNING;
        g_current_task = candidate;
        ++g_context_switches;
        if (next->user_mode) {
            ++g_user_context_switches;
            if (!g_user_preemption_marker_reported && g_user_context_switches >= 1024u) {
                g_user_preemption_marker_reported = true;
                larativa_serial_write("[PASS] M10 ring-3 timer preemption reached 1024 user-context selections.\n");
            }
        }

        if (g_switch_trace_count < 6u && candidate != LARATIVA_TASK_BOOTSTRAP_ID) {
            larativa_serial_write("[SCHED-TRACE] Switch to task ");
            larativa_serial_write_u64(candidate);
            larativa_serial_write("; resume frame validated.\n");
            trace_task_context(next);
            ++g_switch_trace_count;
        }

        /* Switch CR3 before returning into a task's private user mappings. */
        if (next->address_space_root &&
            next->address_space_root != larativa_vmm_current_root() &&
            !larativa_vmm_activate_root(next->address_space_root)) {
            larativa_serial_write("[PROC-FAULT] Address-space activation failed; halting safely.\n");
            larativa_cli();
            for (;;) larativa_hlt();
        }

        /* Prepare the privilege-transition kernel stack in the TSS. */
        if (candidate == LARATIVA_TASK_BOOTSTRAP_ID) {
            larativa_gdt_set_rsp0(next->saved_frame->rsp);
        } else if (next->stack.active) {
            larativa_gdt_set_rsp0(next->stack.stack_top);
        }
        return next->saved_frame;
    }

    /* No other task is runnable; continue the current task unless it has exited. */
    if (previous->state == TASK_READY) {
        previous->state = TASK_RUNNING;
        return previous->saved_frame;
    }

    larativa_serial_write("[SCHED] No runnable task and bootstrap idle context is unavailable.\n");
    larativa_cli();
    for (;;) larativa_hlt();
}

static uint32_t find_unused_task_slot(void) {
    for (uint32_t i = 1u; i < g_task_count; ++i)
        if (g_task_records[i].state == TASK_UNUSED) return i;
    if (g_task_count < LARATIVA_MAX_TASKS) return g_task_count;
    return UINT32_MAX;
}

static void publish_task_slot(uint32_t id) {
    if (id >= g_task_count) g_task_count = id + 1u;
}

/* Failed task construction must not silently leak a guarded stack. If immediate
   rollback fails, publish a DEAD task so the bootstrap reaper can retry it. */
static void discard_reserved_task_slot(uint32_t id, larativa_task_record_t *task) {
    if (!task) return;
    task->id = id;
    task->entry = NULL;
    task->argument = NULL;
    task->saved_frame = NULL;
    task->address_space_root = g_kernel_address_space;
    task->user_stack_base = 0;
    task->user_stack_top = 0;
    task->user_mode = false;
    task->resources_reaped = true;
    task->mailbox.head = 0;
    task->mailbox.count = 0;
    task->name[0] = '\0';
    if (task->stack.active && !larativa_guarded_stack_destroy(&task->stack)) {
        publish_task_slot(id);
        task->state = TASK_DEAD;
        larativa_serial_write("[REAPER] Task construction rollback retained a guarded stack for retry.\n");
        return;
    }
    task->state = TASK_UNUSED;
}

static void LARATIVA_MS_ABI worker_a(void *argument) {
    (void)argument;
    bool sent = false;
    for (;;) {
        if (!sent) {
            sent = larativa_ipc_send(2u, LARATIVA_IPC_TEST_TYPE, LARATIVA_IPC_TEST_VALUE);
        }
        ++g_worker_a_iterations;
        __asm__ __volatile__("sti; hlt" ::: "memory");
    }
}

static void LARATIVA_MS_ABI worker_b(void *argument) {
    (void)argument;
    for (;;) {
        larativa_ipc_message_t message;
        if (larativa_ipc_receive(&message) &&
            message.sender == 1u &&
            message.type == LARATIVA_IPC_TEST_TYPE &&
            message.value == LARATIVA_IPC_TEST_VALUE) {
            g_ipc_self_test_passed = true;
        }
        ++g_worker_b_iterations;
        __asm__ __volatile__("sti; hlt" ::: "memory");
    }
}

bool larativa_scheduler_init(void) {
    if (g_scheduler_initialized) return false;
    /* Capture the active firmware/kernel root before initializing task records. */
    g_kernel_address_space = larativa_vmm_current_root();
    if (!g_kernel_address_space) return false;
    for (uint32_t i = 0; i < LARATIVA_MAX_TASKS; ++i) {
        g_task_records[i].id = i;
        g_task_records[i].state = TASK_UNUSED;
        g_task_records[i].name[0] = '\0';
        g_task_records[i].entry = NULL;
        g_task_records[i].argument = NULL;
        g_task_records[i].saved_frame = NULL;
        g_task_records[i].stack.active = false;
        g_task_records[i].stack.mapped = false;
        g_task_records[i].address_space_root = g_kernel_address_space;
        g_task_records[i].user_stack_base = 0;
        g_task_records[i].user_stack_top = 0;
        g_task_records[i].user_mode = false;
        g_task_records[i].resources_reaped = false;
        g_task_records[i].mailbox.head = 0;
        g_task_records[i].mailbox.count = 0;
    }
    g_task_count = 1;
    g_current_task = LARATIVA_TASK_BOOTSTRAP_ID;
    g_task_records[0].state = TASK_RUNNING;
    copy_task_name(g_task_records[0].name, "bootstrap-idle");
    g_ticks = 0;
    g_context_switches = 0;
    g_user_context_switches = 0;
    g_user_preemption_marker_reported = false;
    g_worker_a_iterations = 0;
    g_worker_b_iterations = 0;
    g_ipc_self_test_passed = false;
    g_switch_trace_count = 0;
    g_runtime_self_test_reported = false;
    g_scheduler_initialized = true;
    larativa_serial_write("[SCHED] Scheduler initialized; bootstrap context registered as task 0.\n");
    return true;
}

uint32_t larativa_scheduler_create_task(const char *name,
                                        larativa_task_entry_t entry,
                                        void *argument,
                                        uint64_t stack_pages) {
    if (!g_scheduler_initialized || !entry || stack_pages < 2u) return UINT32_MAX;
    uint64_t irq_flags = larativa_irq_save();
    uint32_t id = find_unused_task_slot();
    if (id == UINT32_MAX) { larativa_irq_restore(irq_flags); return UINT32_MAX; }

    larativa_task_record_t *task = &g_task_records[id];
    task->state = TASK_REAPING; /* Reserve slot while allocating the guarded stack. */
    task->id = id;
    copy_task_name(task->name, name);
    task->stack.active = false;
    task->stack.mapped = false;
    if (!larativa_guarded_stack_create_owned(stack_pages, "task-kernel-stack",
            LARATIVA_STACK_KIND_TASK_KERNEL, id, task->name, false, &task->stack) ||
        !larativa_guarded_stack_verify(&task->stack)) {
        discard_reserved_task_slot(id, task);
        larativa_irq_restore(irq_flags);
        return UINT32_MAX;
    }
    task->saved_frame = make_initial_frame(&task->stack, id);
    if (!task->saved_frame || !task_frame_is_within_stack(task, task->saved_frame)) {
        larativa_serial_write("[SCHED-FAULT] Initial task frame failed ABI/stack validation; frame_ptr=");
        larativa_serial_write_hex64((uint64_t)(uintptr_t)task->saved_frame);
        larativa_serial_write(" stack_base=");
        larativa_serial_write_hex64(task->stack.stack_base);
        larativa_serial_write(" stack_top=");
        larativa_serial_write_hex64(task->stack.stack_top);
        larativa_serial_write("\n");
        discard_reserved_task_slot(id, task);
        larativa_irq_restore(irq_flags);
        return UINT32_MAX;
    }

    task->id = id;
    task->entry = entry;
    task->argument = argument;
    task->address_space_root = g_kernel_address_space;
    task->user_mode = false;
    task->resources_reaped = false;
    task->user_stack_base = 0;
    task->user_stack_top = 0;
    task->mailbox.head = 0;
    task->mailbox.count = 0;
    publish_task_slot(id);
    task->state = TASK_READY;
    trace_task_context(task);
    larativa_serial_write("[SCHED] Created task ");
    larativa_serial_write_u64(id);
    larativa_serial_write(": ");
    larativa_serial_write(task->name);
    larativa_serial_write("\n");
    larativa_irq_restore(irq_flags);
    return id;
}

uint32_t larativa_scheduler_create_user_task(const char *name, uint64_t address_space_root,
                                             uint64_t entry_point, uint64_t user_stack_base,
                                             uint64_t user_stack_top) {
    if (!g_scheduler_initialized || !larativa_vmm_root_is_valid(address_space_root) ||
        address_space_root == g_kernel_address_space ||
        !larativa_vmm_space_user_range(address_space_root, entry_point, 1u, false, true) ||
        user_stack_top <= user_stack_base ||
        !larativa_vmm_space_user_range(address_space_root, user_stack_top - 1u, 1u, true, false))
        return UINT32_MAX;

    uint64_t irq_flags = larativa_irq_save();
    uint32_t id = find_unused_task_slot();
    if (id == UINT32_MAX) { larativa_irq_restore(irq_flags); return UINT32_MAX; }
    larativa_task_record_t *task = &g_task_records[id];
    task->state = TASK_REAPING;
    task->id = id;
    copy_task_name(task->name, name);
    task->stack.active = false;
    task->stack.mapped = false;
    if (!larativa_guarded_stack_create_owned(8u, "task-kernel-stack",
            LARATIVA_STACK_KIND_TASK_KERNEL, id, task->name, false, &task->stack) ||
        !larativa_guarded_stack_verify(&task->stack)) {
        discard_reserved_task_slot(id, task);
        larativa_irq_restore(irq_flags);
        return UINT32_MAX;
    }
    task->user_mode = true;
    task->address_space_root = address_space_root;
    task->user_stack_base = user_stack_base;
    task->user_stack_top = user_stack_top;
    task->saved_frame = make_user_initial_frame(&task->stack, entry_point, user_stack_top);
    if (!task->saved_frame || !task_frame_is_within_stack(task, task->saved_frame)) {
        discard_reserved_task_slot(id, task);
        larativa_irq_restore(irq_flags);
        return UINT32_MAX;
    }
    task->id = id;
    task->entry = NULL;
    task->argument = NULL;
    task->resources_reaped = false;
    task->mailbox.head = 0;
    task->mailbox.count = 0;
    copy_task_name(task->name, name);
    publish_task_slot(id);
    task->state = TASK_READY;
    larativa_serial_write("[PROC] Created isolated ring-3 task ");
    larativa_serial_write_u64(id);
    larativa_serial_write(": ");
    larativa_serial_write(task->name);
    larativa_serial_write("\n");
    larativa_irq_restore(irq_flags);
    return id;
}

uint32_t larativa_scheduler_current_task_id(void) { return g_current_task; }

bool larativa_scheduler_get_current_task_snapshot(larativa_scheduler_task_snapshot_t *out_snapshot) {
    if (!out_snapshot || !g_scheduler_initialized || g_current_task >= g_task_count) return false;
    const larativa_task_record_t *task = &g_task_records[g_current_task];
    out_snapshot->task_id = task->id;
    out_snapshot->running = task->state == TASK_RUNNING;
    out_snapshot->user_mode = task->user_mode;
    copy_task_name(out_snapshot->name, task->name);
    out_snapshot->kernel_stack = task->stack;
    return true;
}

bool larativa_scheduler_get_task_stack_snapshot(uint32_t task_id,
                                                larativa_guarded_stack_t *out_stack) {
    if (!out_stack || !g_scheduler_initialized || task_id >= g_task_count) return false;
    const larativa_task_record_t *task = &g_task_records[task_id];
    if (task->state == TASK_UNUSED || !task->stack.active) return false;
    *out_stack = task->stack;
    return true;
}

uint32_t larativa_scheduler_count_unreaped_boot_tasks_before(uint32_t exclusive_task_id) {
    if (!g_scheduler_initialized) return UINT32_MAX;
    uint64_t irq_flags = larativa_irq_save();
    uint32_t limit = exclusive_task_id < g_task_count ? exclusive_task_id : g_task_count;
    uint32_t pending = 0;
    for (uint32_t id = 1u; id < limit; ++id) {
        const larativa_task_record_t *task = &g_task_records[id];
        /* User-mode remains set until both process pages and the guarded kernel
           stack have been reclaimed. Include any DEAD/REAPING kernel task too,
           so a boot-time deferred stack cleanup cannot contaminate the baseline. */
        if (task->user_mode || task->state == TASK_DEAD || task->state == TASK_REAPING)
            ++pending;
    }
    larativa_irq_restore(irq_flags);
    return pending;
}

larativa_interrupt_frame_t *larativa_scheduler_exit_current_from_interrupt(larativa_interrupt_frame_t *frame) {
    if (!frame || !g_scheduler_active || g_current_task == LARATIVA_TASK_BOOTSTRAP_ID ||
        g_current_task >= g_task_count) return frame;
    larativa_task_record_t *task = &g_task_records[g_current_task];
    if (task->user_mode) {
        larativa_serial_write("[PROC] RING3_EXIT task=");
        larativa_serial_write_u64(task->id);
        larativa_serial_write(" name=");
        larativa_serial_write(task->name);
        larativa_serial_write("\n");
    }
    task->state = TASK_DEAD;
    return schedule_from_frame(frame);
}

bool larativa_scheduler_prepare_demo_tasks(void) {
    uint32_t sender = larativa_scheduler_create_task("ipc-sender", worker_a, NULL, 4);
    if (sender != 1u) return false;
    uint32_t receiver = larativa_scheduler_create_task("ipc-receiver", worker_b, NULL, 4);
    return receiver == 2u;
}

void LARATIVA_MS_ABI larativa_task_trampoline(uint64_t task_id) {
    if (task_id >= g_task_count || g_task_records[task_id].state == TASK_UNUSED ||
        !g_task_records[task_id].entry) {
        larativa_scheduler_task_exit();
    }
    larativa_task_entry_t entry = g_task_records[task_id].entry;
    void *argument = g_task_records[task_id].argument;
    entry(argument);
    larativa_scheduler_task_exit();
}

void larativa_scheduler_task_exit(void) {
    uint64_t flags = larativa_irq_save();
    (void)flags;
    if (g_current_task == LARATIVA_TASK_BOOTSTRAP_ID || g_current_task >= g_task_count) {
        larativa_serial_write("[SCHED] Invalid attempt to exit bootstrap/unknown task.\n");
        larativa_cli();
        for (;;) larativa_hlt();
    }
    g_task_records[g_current_task].state = TASK_DEAD;
    __asm__ __volatile__("int $0x81" ::: "memory");
    larativa_cli();
    for (;;) larativa_hlt();
}

void larativa_scheduler_yield(void) {
    __asm__ __volatile__("int $0x81" ::: "memory");
}

void larativa_scheduler_block_current(void) {
    if (!g_scheduler_active || g_current_task == LARATIVA_TASK_BOOTSTRAP_ID ||
        g_current_task >= g_task_count) return;
    /* Caller must have interrupts disabled while checking its wait condition. */
    larativa_cli();
    if (g_task_records[g_current_task].state == TASK_RUNNING)
        g_task_records[g_current_task].state = TASK_BLOCKED;
    __asm__ __volatile__("int $0x81" ::: "memory");
    /* A blocked task resumes with IF clear because the interrupt gate saved it. */
    larativa_sti();
}

bool larativa_scheduler_wake_task(uint32_t task_id) {
    if (!g_scheduler_initialized || task_id >= g_task_count) return false;
    uint64_t irq_flags = larativa_irq_save();
    bool woke = g_task_records[task_id].state == TASK_BLOCKED;
    if (woke) g_task_records[task_id].state = TASK_READY;
    larativa_irq_restore(irq_flags);
    return woke;
}

larativa_interrupt_frame_t *larativa_scheduler_on_timer(larativa_interrupt_frame_t *frame) {
    if (g_scheduler_active) ++g_ticks;
    return schedule_from_frame(frame);
}

larativa_interrupt_frame_t *larativa_scheduler_yield_from_interrupt(larativa_interrupt_frame_t *frame) {
    return schedule_from_frame(frame);
}

bool larativa_ipc_send(uint32_t destination_task, uint32_t type, uint64_t value) {
    if (!g_scheduler_initialized || destination_task >= g_task_count ||
        (g_task_records[destination_task].state == TASK_DEAD ||
         g_task_records[destination_task].state == TASK_REAPING ||
         g_task_records[destination_task].state == TASK_UNUSED)) return false;
    uint64_t irq_flags = larativa_irq_save();
    task_mailbox_t *mailbox = &g_task_records[destination_task].mailbox;
    if (mailbox->count >= LARATIVA_MAILBOX_CAPACITY) {
        larativa_irq_restore(irq_flags);
        return false;
    }
    uint8_t index = (uint8_t)((mailbox->head + mailbox->count) % LARATIVA_MAILBOX_CAPACITY);
    mailbox->messages[index].sender = g_current_task;
    mailbox->messages[index].type = type;
    mailbox->messages[index].value = value;
    ++mailbox->count;
    if (g_task_records[destination_task].state == TASK_BLOCKED)
        g_task_records[destination_task].state = TASK_READY;
    larativa_irq_restore(irq_flags);
    return true;
}

bool larativa_ipc_receive(larativa_ipc_message_t *out_message) {
    if (!g_scheduler_initialized || !out_message || g_current_task >= g_task_count) return false;
    uint64_t irq_flags = larativa_irq_save();
    task_mailbox_t *mailbox = &g_task_records[g_current_task].mailbox;
    if (mailbox->count == 0) {
        larativa_irq_restore(irq_flags);
        return false;
    }
    *out_message = mailbox->messages[mailbox->head];
    mailbox->head = (uint8_t)((mailbox->head + 1u) % LARATIVA_MAILBOX_CAPACITY);
    --mailbox->count;
    larativa_irq_restore(irq_flags);
    return true;
}

void larativa_scheduler_reap_dead_tasks(void) {
    if (!g_scheduler_active || g_current_task != LARATIVA_TASK_BOOTSTRAP_ID) return;
    uint64_t irq_flags = larativa_irq_save();
    larativa_process_reap_orphaned();
    for (uint32_t id = 1u; id < g_task_count; ++id) {
        larativa_task_record_t *task = &g_task_records[id];
        if (task->state != TASK_DEAD) continue;
        task->state = TASK_REAPING;

        if (!task->resources_reaped) {
            if (task->user_mode) {
                if (!larativa_process_reap_task(id, task->address_space_root)) {
                    larativa_serial_write("[REAPER] User resources remain busy for task ");
                    larativa_serial_write_u64(id);
                    larativa_serial_write("; will retry from bootstrap context.\n");
                    task->state = TASK_DEAD;
                    continue;
                }
            }
            task->resources_reaped = true;
        }

        if (task->stack.active && !larativa_guarded_stack_destroy(&task->stack)) {
            larativa_serial_write("[REAPER] Kernel stack release failed for task ");
            larativa_serial_write_u64(id);
            larativa_serial_write("; will retry.\n");
            task->state = TASK_DEAD;
            continue;
        }

        task->saved_frame = NULL;
        task->entry = NULL;
        task->argument = NULL;
        task->address_space_root = g_kernel_address_space;
        task->user_stack_base = 0;
        task->user_stack_top = 0;
        task->user_mode = false;
        task->resources_reaped = false;
        task->mailbox.head = 0;
        task->mailbox.count = 0;
        task->name[0] = '\0';
        task->state = TASK_UNUSED;
    }
    larativa_irq_restore(irq_flags);
}

void larativa_scheduler_get_stats(larativa_scheduler_stats_t *out_stats) {
    if (!out_stats) return;
    uint64_t flags = larativa_irq_save();
    out_stats->ticks = g_ticks;
    out_stats->context_switches = g_context_switches;
    out_stats->task_count = g_task_count;
    out_stats->current_task_id = g_current_task;
    out_stats->worker_a_iterations = g_worker_a_iterations;
    out_stats->worker_b_iterations = g_worker_b_iterations;
    out_stats->ipc_self_test_passed = g_ipc_self_test_passed;
    larativa_irq_restore(flags);
}

void larativa_scheduler_start(void) {
    if (!g_scheduler_initialized || g_scheduler_active || g_task_count < 3u) {
        larativa_serial_write("[SCHED] Refusing to start: scheduler/tasks not prepared.\n");
        larativa_cli();
        for (;;) larativa_hlt();
    }

    if (!larativa_lapic_timer_start_100hz()) {
        larativa_serial_write("[SCHED] Local APIC timer could not start.\n");
        larativa_cli();
        for (;;) larativa_hlt();
    }

    g_scheduler_active = true;
    larativa_serial_write("[SCHED] Preemptive round-robin scheduling enabled; kernel ring 0 only.\n");
    larativa_serial_write("[IPC] Per-task bounded mailboxes ready (8 messages/task; non-blocking API).\n");
    larativa_serial_write("[SCHED] Starting interrupt-driven task switching.\n");

    /* Keep periodic diagnostics useful without flooding the serial console. */
    uint64_t next_report = 500;
    for (;;) {
        /* STI; HLT is an atomic idle pattern against the next enabled interrupt. */
        __asm__ __volatile__("sti; hlt" ::: "memory");
        /* Reap only while executing on the bootstrap stack, never on a dead task stack. */
        larativa_scheduler_reap_dead_tasks();
        if (g_ticks >= next_report) {
            larativa_scheduler_stats_t stats;
            larativa_scheduler_get_stats(&stats);
            larativa_serial_write("[SCHED] ticks="); larativa_serial_write_u64(stats.ticks);
            larativa_serial_write(" switches="); larativa_serial_write_u64(stats.context_switches);
            larativa_serial_write(" taskA="); larativa_serial_write_u64(stats.worker_a_iterations);
            larativa_serial_write(" taskB="); larativa_serial_write_u64(stats.worker_b_iterations);
            larativa_serial_write(" IPC="); larativa_serial_write(stats.ipc_self_test_passed ? "PASS\n" : "pending\n");
            if (!g_runtime_self_test_reported &&
                stats.context_switches >= LARATIVA_M8_4_MIN_CONTEXT_SWITCHES &&
                stats.worker_a_iterations != 0 &&
                stats.worker_b_iterations != 0 &&
                stats.ipc_self_test_passed) {
                g_runtime_self_test_reported = true;
                larativa_serial_write("[SCHED] stability_context_switches=");
                larativa_serial_write_u64(stats.context_switches);
                larativa_serial_write("\n");
                larativa_serial_write("[PASS] M8.4 runtime self-test: >=8192 context switches; worker A executed; worker B executed; IPC sender/receiver/payload verified.\n");
            }
            next_report += 500;
        }
    }
}
