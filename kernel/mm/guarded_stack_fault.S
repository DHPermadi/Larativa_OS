/* Test-only supervisor read probes; Win64 kernel ABI passes the address in RCX.
 * Recovery labels RET on the original kernel call stack. */
.text
.p2align 4
.globl larativa_guarded_stack_probe_low
.globl larativa_guarded_stack_probe_low_fault
.globl larativa_guarded_stack_probe_low_recovery
larativa_guarded_stack_probe_low:
larativa_guarded_stack_probe_low_fault:
    movb (%rcx), %al
    retq
larativa_guarded_stack_probe_low_recovery:
    retq
.p2align 4
.globl larativa_guarded_stack_probe_high
.globl larativa_guarded_stack_probe_high_fault
.globl larativa_guarded_stack_probe_high_recovery
larativa_guarded_stack_probe_high:
larativa_guarded_stack_probe_high_fault:
    movb (%rcx), %al
    retq
larativa_guarded_stack_probe_high_recovery:
    retq
