#ifndef LARATIVA_ACTUAL_STACK_OVERFLOW_TEST_H
#define LARATIVA_ACTUAL_STACK_OVERFLOW_TEST_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t free_before;
    uint64_t free_after_create;
    uint64_t alloc_count_before;
    uint64_t alloc_count_after;
    uint64_t task_stack_tag_before;
    uint64_t task_stack_tag_after;
} larativa_actual_stack_overflow_accounting_t;

bool larativa_actual_stack_overflow_test_prepare(void);
bool larativa_actual_stack_overflow_test_get_accounting(
    larativa_actual_stack_overflow_accounting_t *out_accounting);

#endif
