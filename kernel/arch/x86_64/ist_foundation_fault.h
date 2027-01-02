#ifndef LARATIVA_IST_FOUNDATION_FAULT_H
#define LARATIVA_IST_FOUNDATION_FAULT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool armed;
    bool consumed;
    uint64_t expected_cr2;
    uint64_t expected_rip;
    uint64_t recovery_rip;
    uint64_t stack_base;
    uint64_t stack_top;
} larativa_ist_pf_expectation_t;

typedef struct {
    uint64_t vector;
    uint64_t cs;
    uint64_t cr2;
    uint64_t error_code;
    uint64_t rip;
    uint64_t handler_rsp;
    uint64_t saved_rsp;
} larativa_ist_pf_frame_t;

/* Pure one-shot classifier: no state or saved-frame mutation occurs here. */
static inline bool larativa_ist_pf_classify(
    const larativa_ist_pf_expectation_t *expected,
    const larativa_ist_pf_frame_t *frame) {
    if (!expected || !frame || !expected->armed || expected->consumed ||
        expected->expected_rip == 0 || expected->recovery_rip == 0 ||
        expected->stack_top <= expected->stack_base ||
        frame->vector != 14u || (frame->cs & 3u) != 0u ||
        frame->cr2 != expected->expected_cr2 || frame->error_code != 0u ||
        frame->rip != expected->expected_rip ||
        frame->handler_rsp < expected->stack_base ||
        frame->handler_rsp >= expected->stack_top ||
        (frame->saved_rsp >= expected->stack_base &&
         frame->saved_rsp < expected->stack_top)) return false;
    return true;
}

#endif
