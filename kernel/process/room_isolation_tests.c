#include "room_isolation_tests.h"
#ifdef LARATIVA_ROOM_ISOLATION_TEST
#include "process.h"
#include "../mm/memory.h"
#include "../sched/scheduler.h"
#include "../include/larativa_kernel.h"
#define ROOM_PRIVATE_PAGE_OFFSET 0x20000ULL
#define ROOM_DEAD_A_PAGE_OFFSET 0x30000ULL
#define ROOM_MONITOR_MAX_YIELDS 2000000u
extern const uint8_t larativa_room_b_start[], larativa_room_b_end[], larativa_room_b_patch[];
extern const uint8_t larativa_room_a_kernel_start[], larativa_room_a_kernel_end[], larativa_room_a_kernel_patch[];
extern const uint8_t larativa_room_a_bwrite_start[], larativa_room_a_bwrite_end[], larativa_room_a_bwrite_patch[];
extern const uint8_t larativa_room_c_start[], larativa_room_c_end[];
extern const uint8_t larativa_room_reuse_a_start[], larativa_room_reuse_a_end[];
extern const uint8_t larativa_room_reuse_b_start[], larativa_room_reuse_b_end[];
volatile uint64_t larativa_room_kernel_canary = 0x4C4152414B45524EULL;
static uint32_t g_b = UINT32_MAX, g_a_kernel = UINT32_MAX, g_a_bwrite = UINT32_MAX, g_c = UINT32_MAX;
static uint64_t g_b_root;
static bool g_prepared;
static uint64_t patch_offset(const uint8_t *start, const uint8_t *patch) {
    uintptr_t a=(uintptr_t)start, b=(uintptr_t)patch;
    return b>=a ? (uint64_t)(b-a) : UINT64_MAX;
}
static uint32_t spawn_fixture(const uint8_t *start,const uint8_t *end,const uint8_t *patch,
                              uint64_t value,uint64_t private_offset,const char *name) {
    if(!start||!end||end<=start)return UINT32_MAX;
    uint64_t off=patch?patch_offset(start,patch):UINT64_MAX;
    if(patch&&off==UINT64_MAX)return UINT32_MAX;
    return larativa_process_spawn_memory_test_image(start,(uint64_t)(end-start),name,off,value,private_offset);
}
static void fail(const char *why){larativa_serial_write("[FAIL] ROOM_ISOLATION ");larativa_serial_write(why);larativa_serial_write("\n");}
static void marker(const char *what){larativa_serial_write("[ROOM] ");larativa_serial_write(what);larativa_serial_write("\n");}
static bool wait_reaped(uint32_t id){
    for(uint32_t i=0;i<ROOM_MONITOR_MAX_YIELDS;++i){if(!larativa_process_task_active(id))return true;larativa_scheduler_yield();}
    return !larativa_process_task_active(id);
}

static bool run_room_reuse_scrubbing_probe(void) {
    uint64_t a_frames[3] = {0, 0, 0};
    uint64_t b_frames[3] = {0, 0, 0};
    uint32_t a = larativa_process_spawn_room_reuse_scrub_image(
        larativa_room_reuse_a_start,
        (uint64_t)(larativa_room_reuse_a_end - larativa_room_reuse_a_start),
        "room-reuse-room-a", false, NULL, a_frames);
    if (a == UINT32_MAX) { fail("ROOM_REUSE_A_SPAWN_FAILED"); return false; }
    larativa_serial_write("[ROOM-REUSE] A_SPAWNED task=");
    larativa_serial_write_u64(a);
    larativa_serial_write("\n");
    if (!wait_reaped(a)) { fail("ROOM_REUSE_A_REAP_TIMEOUT"); return false; }
    larativa_serial_write("[ROOM-REUSE] A_TEARDOWN_COMPLETE task=");
    larativa_serial_write_u64(a);
    larativa_serial_write("\n");

    uint32_t b = larativa_process_spawn_room_reuse_scrub_image(
        larativa_room_reuse_b_start,
        (uint64_t)(larativa_room_reuse_b_end - larativa_room_reuse_b_start),
        "room-reuse-room-b", true, a_frames, b_frames);
    if (b == UINT32_MAX) { fail("ROOM_REUSE_B_EXACT_FRAME_REUSE_FAILED"); return false; }
    for (uint32_t i = 0; i < 3u; ++i) {
        if (a_frames[i] == 0 || b_frames[i] != a_frames[i]) {
            fail("ROOM_REUSE_PHYSICAL_FRAME_MISMATCH");
            return false;
        }
    }
    larativa_serial_write("[ROOM-REUSE] SAME_PHYSICAL_FRAMES_VERIFIED count=3\n");
    if (!wait_reaped(b)) { fail("ROOM_REUSE_B_REAP_TIMEOUT"); return false; }
    larativa_serial_write("[ROOM-REUSE] B_TEARDOWN_COMPLETE task=");
    larativa_serial_write_u64(b);
    larativa_serial_write("\n");
    return true;
}

static void LARATIVA_MS_ABI room_monitor(void *arg){
    (void)arg;
    if(!wait_reaped(g_a_kernel)||!wait_reaped(g_a_bwrite)){fail("FAULTING_PROCESS_REAP_TIMEOUT");larativa_scheduler_task_exit();}
    uint64_t old_root = 0;
    bool old_a_roots_reaped = !larativa_process_task_get_root(g_a_kernel,&old_root) &&
                              !larativa_process_task_get_root(g_a_bwrite,&old_root);
    if(!old_a_roots_reaped){fail("FAULTING_PROCESS_ROOTS_NOT_REAPED");larativa_scheduler_task_exit();}
    if(!larativa_process_task_active(g_b)){fail("VICTIM_B_DIED_BEFORE_POST_FAULT_CHECK");larativa_scheduler_task_exit();}
    marker("B_ALIVE_AFTER_FAULTS");
    g_c=spawn_fixture(larativa_room_c_start,larativa_room_c_end,NULL,0u,0u,"room-c-replacement");
    if(g_c==UINT32_MAX){fail("PROCESS_C_SPAWN_FAILED");larativa_scheduler_task_exit();}
    uint64_t c_root=0, user_base=larativa_vmm_user_region_base();
    if(!user_base||user_base>UINT64_MAX-ROOM_PRIVATE_PAGE_OFFSET||!larativa_process_task_get_root(g_c,&c_root)){
        fail("PROCESS_C_ROOT_QUERY_FAILED");larativa_scheduler_task_exit();
    }
    bool root_separate_from_b=c_root!=g_b_root;
    bool canary_absent=larativa_process_task_mapping_absent(g_c,user_base+ROOM_PRIVATE_PAGE_OFFSET);
    bool dead_a_mapping_absent=larativa_process_task_mapping_absent(g_c,user_base+ROOM_DEAD_A_PAGE_OFFSET);
    if(!root_separate_from_b||!old_a_roots_reaped||!canary_absent||!dead_a_mapping_absent){fail("PROCESS_C_INHERITED_ROOT_OR_VICTIM_CANARY_MAPPING");larativa_scheduler_task_exit();}
    larativa_serial_write("[ROOM] C_SPAWNED_AFTER_FAULTS task=");larativa_serial_write_u64(g_c);
    larativa_serial_write(" root_separate_from_B=1 old_A_roots_reaped=1 victim_canary_mapping_absent=1 dead_A_mapping_absent=1\n");
    if(!wait_reaped(g_c)){fail("PROCESS_C_REAP_TIMEOUT");larativa_scheduler_task_exit();}
    if(!wait_reaped(g_b)){fail("VICTIM_B_REAP_TIMEOUT");larativa_scheduler_task_exit();}
    if(!run_room_reuse_scrubbing_probe()){larativa_scheduler_task_exit();}
    marker("PROBE_COMPLETE");
    larativa_scheduler_task_exit();
}
bool larativa_room_isolation_tests_prepare(void){
    if(g_prepared||!larativa_vmm_nx_available()){fail("SETUP_PRECONDITION");return false;}
    g_prepared=true; marker("PROBE_BEGIN");
    g_b=spawn_fixture(larativa_room_b_start,larativa_room_b_end,larativa_room_b_patch,
                      UINT64_MAX-1u,ROOM_PRIVATE_PAGE_OFFSET,"room-b-victim");
    if(g_b==UINT32_MAX||!larativa_process_task_get_root(g_b,&g_b_root)){fail("VICTIM_B_SPAWN_OR_ROOT_FAILED");return false;}
    larativa_serial_write("[ROOM] B_SPAWNED task=");larativa_serial_write_u64(g_b);larativa_serial_write("\n");
    larativa_serial_write("[ROOM] EXPECTED_FAULT_A1 symbol=larativa_room_kernel_canary access=read address=");
    larativa_serial_write_hex64((uint64_t)(uintptr_t)&larativa_room_kernel_canary);
    larativa_serial_write("\n");
    g_a_kernel=spawn_fixture(larativa_room_a_kernel_start,larativa_room_a_kernel_end,larativa_room_a_kernel_patch,
        (uint64_t)(uintptr_t)&larativa_room_kernel_canary,ROOM_DEAD_A_PAGE_OFFSET,"room-a-kernel-read");
    if(g_a_kernel==UINT32_MAX){fail("KERNEL_READ_FAULTER_SPAWN_OR_ROOT_FAILED");return false;}
    larativa_serial_write("[ROOM] A_KERNEL_READ_SPAWNED task=");larativa_serial_write_u64(g_a_kernel);larativa_serial_write("\n");
    uint64_t b_canary_address = larativa_vmm_user_region_base() + ROOM_PRIVATE_PAGE_OFFSET;
    larativa_serial_write("[ROOM] EXPECTED_FAULT_A2 symbol=room_b_private_canary access=write address=");
    larativa_serial_write_hex64(b_canary_address);
    larativa_serial_write("\n");
    g_a_bwrite=spawn_fixture(larativa_room_a_bwrite_start,larativa_room_a_bwrite_end,larativa_room_a_bwrite_patch,
        UINT64_MAX-1u,0u,"room-a-b-canary-write");
    if(g_a_bwrite==UINT32_MAX){fail("B_WRITE_FAULTER_SPAWN_OR_ROOT_FAILED");return false;}
    larativa_serial_write("[ROOM] A_B_WRITE_SPAWNED task=");larativa_serial_write_u64(g_a_bwrite);larativa_serial_write("\n");
    if(larativa_scheduler_create_task("room-isolation-monitor",room_monitor,NULL,4u)==UINT32_MAX){fail("MONITOR_TASK_CREATE_FAILED");return false;}
    return true;
}
#endif
