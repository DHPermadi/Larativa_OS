#ifndef LARATIVA_X86_64_IST_H
#define LARATIVA_X86_64_IST_H

#include "larativa_kernel.h"
#include <stdbool.h>
#include <stdint.h>

bool larativa_ist_foundation_init(void);
bool larativa_ist_foundation_ready(void);
bool larativa_ist_page_fault_stack_bounds(uint64_t *out_base, uint64_t *out_top);

#ifdef LARATIVA_IST_FOUNDATION_TEST
bool larativa_ist_foundation_test(void);
bool larativa_ist_foundation_try_recover(const larativa_interrupt_frame_t *frame,
                                          uint64_t handler_rsp, uint64_t cr2_snapshot,
                                          uint64_t *out_recovery_rip);
#endif

#endif
