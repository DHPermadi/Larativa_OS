#define LARATIVA_GUARDED_STACK_FAULT_TEST 1
#include "../kernel/mm/guarded_stack_fault.h"
#include <assert.h>
#include <stdio.h>
static larativa_gsf_expectation_t make_expected(larativa_gsf_state_t state,
                                                 uint64_t address, uint64_t rip) {
    larativa_gsf_expectation_t e = { state, true, false, address, rip, rip + 8u };
    return e;
}
static larativa_gsf_frame_t make_frame(uint64_t vector, uint64_t cs, uint64_t cr2,
                                       uint64_t error, uint64_t rip) {
    larativa_gsf_frame_t f = { vector, cs, cr2, error, rip };
    return f;
}
int main(void) {
    const uint64_t low = 0xFFFF900000001000ULL, high = 0xFFFF900000004000ULL;
    const uint64_t low_rip = 0x10001000ULL, high_rip = 0x10002000ULL;
    larativa_gsf_expectation_t e = make_expected(LARATIVA_GSF_EXPECT_LOW_GUARD, low, low_rip);
    larativa_gsf_frame_t f = make_frame(14, 8, low, 0, low_rip);
    assert(larativa_gsf_classify(&e, &f));
    e.consumed = true;
    assert(!larativa_gsf_classify(&e, &f));
    e = make_expected(LARATIVA_GSF_EXPECT_HIGH_GUARD, high, high_rip);
    f = make_frame(14, 8, high, 0, high_rip);
    assert(larativa_gsf_classify(&e, &f));
    e = make_expected(LARATIVA_GSF_EXPECT_LOW_GUARD, low, low_rip);
    f = make_frame(14, 8, low + 16u, 0, low_rip);
    assert(!larativa_gsf_classify(&e, &f));
    f = make_frame(14, 8, low, 2, low_rip);
    assert(!larativa_gsf_classify(&e, &f));
    f = make_frame(14, 8, low, 4, low_rip);
    assert(!larativa_gsf_classify(&e, &f));
    f = make_frame(14, 11, low, 0, low_rip);
    assert(!larativa_gsf_classify(&e, &f));
    f = make_frame(14, 8, low, 0, low_rip + 1u);
    assert(!larativa_gsf_classify(&e, &f));
    f = make_frame(14, 8, low, 0, low_rip);
    e.state = LARATIVA_GSF_DISARMED;
    assert(!larativa_gsf_classify(&e, &f));
    e.state = LARATIVA_GSF_EXPECT_LOW_GUARD;
    e.test_context_active = false;
    assert(!larativa_gsf_classify(&e, &f)); /* outside guarded test context */
    e.test_context_active = true;
    e.consumed = true;
    assert(!larativa_gsf_classify(&e, &f));
    e.consumed = false;
    f.vector = 13;
    assert(!larativa_gsf_classify(&e, &f));
    puts("PASS: guarded-stack classifier exact low/high and all rejection cases");
    return 0;
}
