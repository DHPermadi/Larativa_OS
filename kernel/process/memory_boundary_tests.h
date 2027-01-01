#ifndef LARATIVA_MEMORY_BOUNDARY_TESTS_H
#define LARATIVA_MEMORY_BOUNDARY_TESTS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef LARATIVA_MEMORY_BOUNDARY_TEST
bool larativa_memory_boundary_tests_prepare(uint64_t framebuffer_base);
#endif

#endif
