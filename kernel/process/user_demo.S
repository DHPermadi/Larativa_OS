/* Ring-3 context-switch smoke program. Select a stress variant at build time. */
#ifndef LARATIVA_USER_DEMO_VARIANT
#define LARATIVA_USER_DEMO_VARIANT 1
#endif
#ifndef LARATIVA_REAPER_STRESS_FAST
#define LARATIVA_REAPER_STRESS_FAST 0
#endif
#ifndef LARATIVA_ENABLE_PROCESS_REAPER_STRESS
#define LARATIVA_ENABLE_PROCESS_REAPER_STRESS 0
#endif
#if LARATIVA_REAPER_STRESS_FAST == 1 && LARATIVA_ENABLE_PROCESS_REAPER_STRESS != 1
#error LARATIVA_REAPER_STRESS_FAST requires LARATIVA_ENABLE_PROCESS_REAPER_STRESS=1
#endif

.text
.p2align 4
.globl larativa_user_demo_start
.globl larativa_user_demo_end
larativa_user_demo_start:
    movq $1, %rax
    leaq .Luser_message(%rip), %rdi
    movq $(.Luser_message_end-.Luser_message), %rsi
    int $0x80

#if LARATIVA_REAPER_STRESS_FAST == 1
    /* Test-only reaper workload: one cooperative yield, then process exit. */
    movq $3, %rax
    int $0x80
    movq $0, %rax
    int $0x80
#elif LARATIVA_USER_DEMO_VARIANT == 1
    /* Normal demo keeps its full repeated CPL3 -> CPL0 yield coverage. */
    movl $16, %ecx
.Luser_yield_loop:
    movq $3, %rax
    int $0x80
    loop .Luser_yield_loop
    movq $0, %rax
    int $0x80
#elif LARATIVA_USER_DEMO_VARIANT == 2
    /* Timer preemption must preserve a user frame whose RSP remains valid. */
.Luser_spin_loop:
    pause
    jmp .Luser_spin_loop
#elif LARATIVA_USER_DEMO_VARIANT == 3
    /* Deliberately clobber only the user RSP; a tight loop must not freeze kernel. */
    xorq %rsp, %rsp
.Luser_zero_rsp_loop:
    pause
    jmp .Luser_zero_rsp_loop
#else
#error Unsupported LARATIVA_USER_DEMO_VARIANT (use 1=yield, 2=loop, 3=zero-rsp)
#endif

.p2align 4
.Luser_message:
    .ascii "[USER] LARATIVA ring-3 process reached syscall boundary\n"
.Luser_message_end:
larativa_user_demo_end:
