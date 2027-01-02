/* Opt-in deterministic actual guarded task-stack overflow probe. */
.text
.p2align 4
.globl larativa_actual_stack_overflow_recurse
.globl larativa_actual_stack_overflow_probe_fault
.globl larativa_actual_stack_overflow_write_address
.globl larativa_actual_stack_overflow_write_fault

/* Microsoft x64 ABI: RCX carries depth. Each frame consumes 4 KiB and writes at RSP. */
larativa_actual_stack_overflow_recurse:
    subq $4096, %rsp
larativa_actual_stack_overflow_probe_fault:
    movq %rcx, (%rsp)
    incq %rcx
    /* 32-byte home area plus 8-byte alignment before CALL. */
    subq $40, %rsp
    callq larativa_actual_stack_overflow_recurse
    ud2

/* Negative-test writer: target is a foreign low guard or this task's high guard. */
larativa_actual_stack_overflow_write_address:
larativa_actual_stack_overflow_write_fault:
    movb $0xA5, (%rcx)
    retq
