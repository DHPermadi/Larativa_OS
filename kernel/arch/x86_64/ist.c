#include "ist.h"
#include "cpu.h"
#include "larativa_kernel.h"
#include "../../mm/memory.h"

#define LARATIVA_IST_STACK_PAGES 4u
#define LARATIVA_IST_DF_TAG "ist-double-fault"
#define LARATIVA_IST_PF_TAG "ist-page-fault"

static larativa_guarded_stack_t g_double_fault_ist;
static larativa_guarded_stack_t g_page_fault_ist;
static bool g_ist_ready;

bool larativa_ist_foundation_ready(void) {
    return g_ist_ready;
}

bool larativa_ist_page_fault_stack_bounds(uint64_t *out_base, uint64_t *out_top) {
    if (!out_base || !out_top || !g_ist_ready ||
        !g_page_fault_ist.active || !g_page_fault_ist.mapped) return false;
    *out_base = g_page_fault_ist.stack_base;
    *out_top = g_page_fault_ist.stack_top;
    return *out_top > *out_base;
}

bool larativa_ist_foundation_init(void) {
    if (g_ist_ready) return true;
    larativa_cli();

    if (!larativa_guarded_stack_create_owned(LARATIVA_IST_STACK_PAGES,
            LARATIVA_IST_DF_TAG, LARATIVA_STACK_KIND_IST_DOUBLE_FAULT,
            LARATIVA_STACK_OWNER_ID_NONE, NULL, true, &g_double_fault_ist)) {
        larativa_serial_write("[FATAL] IST foundation: guarded Double Fault allocation failed.\n");
        return false;
    }
    if (!larativa_guarded_stack_verify(&g_double_fault_ist) ||
        g_double_fault_ist.page_count != LARATIVA_IST_STACK_PAGES ||
        (g_double_fault_ist.stack_top & 0xFULL) != 0) {
        larativa_serial_write("[FATAL] IST foundation: Double Fault mapping/guard verification failed.\n");
        return false;
    }

    if (!larativa_guarded_stack_create_owned(LARATIVA_IST_STACK_PAGES,
            LARATIVA_IST_PF_TAG, LARATIVA_STACK_KIND_IST_PAGE_FAULT,
            LARATIVA_STACK_OWNER_ID_NONE, NULL, true, &g_page_fault_ist)) {
        larativa_serial_write("[FATAL] IST foundation: guarded Page Fault allocation failed.\n");
        return false;
    }
    if (!larativa_guarded_stack_verify(&g_page_fault_ist) ||
        g_page_fault_ist.page_count != LARATIVA_IST_STACK_PAGES ||
        (g_page_fault_ist.stack_top & 0xFULL) != 0) {
        larativa_serial_write("[FATAL] IST foundation: Page Fault mapping/guard verification failed.\n");
        return false;
    }

    if (!larativa_gdt_configure_exception_ists(g_double_fault_ist.stack_top,
                                                g_page_fault_ist.stack_top) ||
        larativa_gdt_ist_value(1) != g_double_fault_ist.stack_top ||
        larativa_gdt_ist_value(4) != g_page_fault_ist.stack_top) {
        larativa_serial_write("[FATAL] IST foundation: TSS IST1/IST4 readback failed.\n");
        return false;
    }

    /* Only expose IDT vector 14 / IST4 after its TSS pointer is valid. */
    if (!larativa_idt_enable_exception_ists() ||
        larativa_idt_ist_index(8) != 1u || larativa_idt_ist_index(14) != 4u) {
        larativa_serial_write("[FATAL] IST foundation: IDT vector 8/14 IST readback failed.\n");
        return false;
    }

    g_ist_ready = true;
    larativa_serial_write("[CORE] Guarded exception IST1/IST4 foundation active; RSP0, NMI IST2 and Machine Check IST3 unchanged.\n");
    return true;
}

#ifdef LARATIVA_IST_FOUNDATION_TEST
#include "ist_foundation_fault.h"

extern void larativa_ist_pf_probe(uint64_t address);
extern uint8_t larativa_ist_pf_probe_fault[];
extern uint8_t larativa_ist_pf_probe_recovery[];

static larativa_ist_pf_expectation_t g_pf_expectation;
static uint64_t g_pf_handler_rsp;
static uint64_t g_pf_saved_rsp;
static uint32_t g_pf_recovery_count;
static uint32_t g_pf_unexpected_count;

bool larativa_ist_foundation_try_recover(const larativa_interrupt_frame_t *frame,
                                          uint64_t handler_rsp, uint64_t cr2_snapshot,
                                          uint64_t *out_recovery_rip) {
    if (!frame || !out_recovery_rip || !g_ist_ready) return false;
    larativa_ist_pf_frame_t sample = {
        frame->vector, frame->cs, cr2_snapshot, frame->error_code,
        frame->rip, handler_rsp, frame->rsp
    };
    if (!larativa_ist_pf_classify(&g_pf_expectation, &sample)) {
        if (g_pf_expectation.armed) ++g_pf_unexpected_count;
        return false;
    }
    g_pf_expectation.consumed = true;
    g_pf_expectation.armed = false;
    g_pf_handler_rsp = handler_rsp;
    g_pf_saved_rsp = frame->rsp;
    ++g_pf_recovery_count;
    *out_recovery_rip = g_pf_expectation.recovery_rip;
    return true;
}

bool larativa_ist_foundation_test(void) {
    if (!g_ist_ready ||
        !larativa_guarded_stack_verify(&g_double_fault_ist) ||
        !larativa_guarded_stack_verify(&g_page_fault_ist) ||
        larativa_gdt_ist_value(1) != g_double_fault_ist.stack_top ||
        larativa_gdt_ist_value(4) != g_page_fault_ist.stack_top ||
        larativa_idt_ist_index(8) != 1u || larativa_idt_ist_index(14) != 4u ||
        larativa_idt_ist_index(13) != 0u ||
        larativa_phys_active_tag_count(LARATIVA_IST_DF_TAG) != 1u ||
        larativa_phys_active_tag_count(LARATIVA_IST_PF_TAG) != 1u ||
        larativa_gdt_ist_value(2) == 0 || larativa_gdt_ist_value(3) == 0) {
        larativa_serial_write("[FAIL] IST foundation TSS/IDT/guard/accounting configuration failed.\n");
        return false;
    }

    larativa_serial_write("[PASS] IST_FOUNDATION_CONFIG pf_ist=4 df_ist=1 pf_pages=4 df_pages=4\n");
    larativa_serial_write("[PASS] IST_FOUNDATION_ACCOUNTING df_tag=1 pf_tag=1 df_pages=4 pf_pages=4 df_guards=2 pf_guards=2 retained=1\n");
    larativa_serial_write("[INFO] IST_FOUNDATION_TSS df_vector=8 df_ist1=");
    larativa_serial_write_hex64(larativa_gdt_ist_value(1));
    larativa_serial_write(" pf_vector=14 pf_ist4=");
    larativa_serial_write_hex64(larativa_gdt_ist_value(4));
    larativa_serial_write("\n");

    g_pf_recovery_count = 0;
    g_pf_unexpected_count = 0;
    g_pf_handler_rsp = 0;
    g_pf_saved_rsp = 0;
    g_pf_expectation.armed = true;
    g_pf_expectation.consumed = false;
#ifdef LARATIVA_IST_FOUNDATION_NEGATIVE
    g_pf_expectation.expected_cr2 = g_page_fault_ist.guard_low + 16u;
#else
    g_pf_expectation.expected_cr2 = g_page_fault_ist.guard_low;
#endif
    g_pf_expectation.expected_rip = (uint64_t)(uintptr_t)larativa_ist_pf_probe_fault;
    g_pf_expectation.recovery_rip = (uint64_t)(uintptr_t)larativa_ist_pf_probe_recovery;
    g_pf_expectation.stack_base = g_page_fault_ist.stack_base;
    g_pf_expectation.stack_top = g_page_fault_ist.stack_top;

#ifdef LARATIVA_IST_FOUNDATION_NEGATIVE
    larativa_serial_write("[INFO] IST_FOUNDATION_NEGATIVE expected_cr2=");
    larativa_serial_write_hex64(g_pf_expectation.expected_cr2);
    larativa_serial_write(" probe_cr2=");
    larativa_serial_write_hex64(g_page_fault_ist.guard_low);
    larativa_serial_write(" probe_rip=");
    larativa_serial_write_hex64(g_pf_expectation.expected_rip);
    larativa_serial_write("\n");
#endif

    /* Deliberate read fault. This function was called from normal kernel RSP. */
    larativa_ist_pf_probe(g_page_fault_ist.guard_low);

#ifdef LARATIVA_IST_FOUNDATION_NEGATIVE
    larativa_serial_write("[FAIL] IST negative CR2 mismatch was unexpectedly recovered.\n");
    return false;
#else
    if (!g_pf_expectation.consumed || g_pf_expectation.armed ||
        g_pf_recovery_count != 1u || g_pf_unexpected_count != 0u ||
        g_pf_handler_rsp < g_page_fault_ist.stack_base ||
        g_pf_handler_rsp >= g_page_fault_ist.stack_top ||
        (g_pf_saved_rsp >= g_page_fault_ist.stack_base &&
         g_pf_saved_rsp < g_page_fault_ist.stack_top) ||
        !larativa_guarded_stack_verify(&g_double_fault_ist) ||
        !larativa_guarded_stack_verify(&g_page_fault_ist) ||
        larativa_phys_active_tag_count(LARATIVA_IST_DF_TAG) != 1u ||
        larativa_phys_active_tag_count(LARATIVA_IST_PF_TAG) != 1u) {
        larativa_serial_write("[FAIL] IST PF handler/saved RSP or retained-allocation acceptance failed.\n");
        return false;
    }

    larativa_serial_write("[PASS] IST_FOUNDATION_PF_SWITCH handler_rsp=");
    larativa_serial_write_hex64(g_pf_handler_rsp);
    larativa_serial_write(" pf_stack_base=");
    larativa_serial_write_hex64(g_page_fault_ist.stack_base);
    larativa_serial_write(" pf_stack_top=");
    larativa_serial_write_hex64(g_page_fault_ist.stack_top);
    larativa_serial_write(" saved_rsp=");
    larativa_serial_write_hex64(g_pf_saved_rsp);
    larativa_serial_write("\n");
    larativa_serial_write("[PASS] IST_FOUNDATION_RECOVERY recovery=1 unexpected=0\n");
    larativa_serial_write("[PASS] IST_FOUNDATION_ACCEPTANCE pf_ist=1 df_config=1 recovery=1 retained=1\n");
    return true;
#endif
}
#endif
