#include "../kernel/arch/x86_64/ist_foundation_fault.h"
#include <assert.h>
#include <stdio.h>

static larativa_ist_pf_expectation_t make_expectation(void) {
    larativa_ist_pf_expectation_t e = {
        true, false, 0xFFFF900000001000ULL, 0x10001000ULL, 0x10001008ULL,
        0xFFFF900000002000ULL, 0xFFFF900000006000ULL
    };
    return e;
}
static larativa_ist_pf_frame_t make_frame(void) {
    larativa_ist_pf_frame_t f = {
        14u, 8u, 0xFFFF900000001000ULL, 0u, 0x10001000ULL,
        0xFFFF900000003000ULL, 0xFFFF800000100000ULL
    };
    return f;
}
int main(void) {
    larativa_ist_pf_expectation_t e = make_expectation();
    larativa_ist_pf_frame_t f = make_frame();
    assert(larativa_ist_pf_classify(&e, &f));

    f.cr2 += 16u; assert(!larativa_ist_pf_classify(&e, &f));
    f = make_frame(); f.error_code = 2u; assert(!larativa_ist_pf_classify(&e, &f));
    f = make_frame(); f.rip += 1u; assert(!larativa_ist_pf_classify(&e, &f));
    f = make_frame(); f.cs = 0x23u; assert(!larativa_ist_pf_classify(&e, &f));
    f = make_frame(); f.handler_rsp = e.stack_base - 8u; assert(!larativa_ist_pf_classify(&e, &f));
    f = make_frame(); f.handler_rsp = e.stack_top; assert(!larativa_ist_pf_classify(&e, &f));
    f = make_frame(); f.saved_rsp = e.stack_base + 8u; assert(!larativa_ist_pf_classify(&e, &f));
    f = make_frame(); f.vector = 13u; assert(!larativa_ist_pf_classify(&e, &f));

    e = make_expectation(); e.armed = false; f = make_frame();
    assert(!larativa_ist_pf_classify(&e, &f));
    e = make_expectation(); e.consumed = true;
    assert(!larativa_ist_pf_classify(&e, &f));

    puts("PASS: IST PF classifier exact one-shot switch and all rejection cases");
    return 0;
}
