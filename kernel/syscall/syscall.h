#ifndef LARATIVA_SYSCALL_H
#define LARATIVA_SYSCALL_H
#include "../include/larativa_kernel.h"
larativa_interrupt_frame_t *larativa_syscall_dispatch(larativa_interrupt_frame_t *frame);
#endif
