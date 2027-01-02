/* Test-only supervisor read probe; caller executes on its ordinary kernel stack. */
.text
.p2align 4
.globl larativa_ist_pf_probe
.globl larativa_ist_pf_probe_fault
.globl larativa_ist_pf_probe_recovery
larativa_ist_pf_probe:
larativa_ist_pf_probe_fault:
    movb (%rcx), %al
    retq
larativa_ist_pf_probe_recovery:
    retq
