#ifndef LARATIVA_GUARDED_STACK_FAULT_H
#define LARATIVA_GUARDED_STACK_FAULT_H
#include <stdbool.h>
#include <stdint.h>
#if defined(LARATIVA_GUARDED_STACK_FAULT_TEST) && LARATIVA_GUARDED_STACK_FAULT_TEST == 1
typedef enum {
    LARATIVA_GSF_DISARMED = 0,
    LARATIVA_GSF_EXPECT_LOW_GUARD,
    LARATIVA_GSF_LOW_RECOVERED,
    LARATIVA_GSF_EXPECT_HIGH_GUARD,
    LARATIVA_GSF_COMPLETE
} larativa_gsf_state_t;
typedef struct {
    uint64_t vector, cs, cr2, error_code, rip;
} larativa_gsf_frame_t;
typedef struct {
    larativa_gsf_state_t state;
    bool test_context_active;
    bool consumed;
    uint64_t expected_cr2, expected_rip, recovery_rip;
} larativa_gsf_expectation_t;
/* Pure classifier: it never mutates state or the supplied exception frame. */
static inline bool larativa_gsf_classify(const larativa_gsf_expectation_t *expected,
                                         const larativa_gsf_frame_t *frame) {
    if (!expected || !frame || !expected->test_context_active || expected->consumed ||
        frame->vector != 14u || (frame->cs & 3u) != 0u ||
        frame->cr2 != expected->expected_cr2 || frame->error_code != 0u ||
        frame->rip != expected->expected_rip || expected->recovery_rip == 0u)
        return false;
    return expected->state == LARATIVA_GSF_EXPECT_LOW_GUARD ||
           expected->state == LARATIVA_GSF_EXPECT_HIGH_GUARD;
}
#endif
#endif
