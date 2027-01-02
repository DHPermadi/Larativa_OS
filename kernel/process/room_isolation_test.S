/* Test-only two-room Ring-3 memory and fault isolation fixtures. */
.text
.macro RW msg, end
 movq $1,%rax
 leaq \msg(%rip),%rdi
 movq $(\end-\msg),%rsi
 int $0x80
.endm
.macro RX
 movq $0,%rax
 int $0x80
.endm
.macro RY
 movq $3,%rax
 int $0x80
.endm
.p2align 4
.globl larativa_room_b_start,larativa_room_b_end,larativa_room_b_patch
larativa_room_b_start:
 movw %cs,%ax
 cmpw $0x23,%ax
 jne .Lb_bad
 movq larativa_room_b_patch(%rip),%r12
 movabsq $0x4C4152414243414E,%rcx
 movq %rcx,(%r12)
 RW .Lb_before,.Lb_before_end
 movl $512,%ecx
.Lb_wait: RY; decl %ecx; jnz .Lb_wait
 movq (%r12),%rdx
 movabsq $0x4C4152414243414E,%rcx
 cmpq %rcx,%rdx
 jne .Lb_bad
 RW .Lb_ok,.Lb_ok_end
 RX
.Lb_bad: RW .Lb_fail,.Lb_fail_end; RX
.p2align 3
larativa_room_b_patch: .quad 0
.Lb_before: .ascii "[USER] ROOM_B_ALIVE_BEFORE\n"
.Lb_before_end:
.Lb_ok: .ascii "[USER] ROOM_B_CANARY_UNCHANGED\n"
.Lb_ok_end:
.Lb_fail: .ascii "[FAIL] ROOM_B_CANARY_CHANGED\n"
.Lb_fail_end:
larativa_room_b_end:
.p2align 4
.globl larativa_room_a_kernel_start,larativa_room_a_kernel_end,larativa_room_a_kernel_patch
larativa_room_a_kernel_start:
 movw %cs,%ax
 cmpw $0x23,%ax
 jne .Lak_bad
 leaq larativa_room_a_kernel_start(%rip),%r13
 addq $0x30000,%r13
 movabsq $0x4C41524153454C46,%rcx
 movq %rcx,(%r13)
 movq (%r13),%rax
 cmpq %rcx,%rax
 jne .Lak_bad
 RW .Lak_ok,.Lak_ok_end
 movq larativa_room_a_kernel_patch(%rip),%r12
 movq (%r12),%rax
 RW .Lak_bad_text,.Lak_bad_text_end
 RX
.Lak_bad: RW .Lak_bad_text,.Lak_bad_text_end; RX
.p2align 3
larativa_room_a_kernel_patch: .quad 0
.Lak_ok: .ascii "[USER] ROOM_A_KERNEL_SELF_CANARY_OK\n"
.Lak_ok_end:
.Lak_bad_text: .ascii "[FAIL] ROOM_A_KERNEL_READ_WAS_NOT_BLOCKED_OR_SELF_CHECK_FAILED\n"
.Lak_bad_text_end:
larativa_room_a_kernel_end:
.p2align 4
.globl larativa_room_a_bwrite_start,larativa_room_a_bwrite_end,larativa_room_a_bwrite_patch
larativa_room_a_bwrite_start:
 movw %cs,%ax
 cmpw $0x23,%ax
 jne .Lab_bad
 leaq .Lab_self(%rip),%r12
 movq (%r12),%rax
 movabsq $0x4C41524153454C46,%rcx
 cmpq %rcx,%rax
 jne .Lab_bad
 RW .Lab_ok,.Lab_ok_end
 movq larativa_room_a_bwrite_patch(%rip),%r12
 movabsq $0xBAD1BAD1BAD1BAD1,%rcx
 movq %rcx,(%r12)
 RW .Lab_bad_text,.Lab_bad_text_end
 RX
.Lab_bad: RW .Lab_bad_text,.Lab_bad_text_end; RX
.p2align 3
.Lab_self: .quad 0x4C41524153454C46
larativa_room_a_bwrite_patch: .quad 0
.Lab_ok: .ascii "[USER] ROOM_A_B_WRITE_SELF_CANARY_OK\n"
.Lab_ok_end:
.Lab_bad_text: .ascii "[FAIL] ROOM_A_B_CANARY_WRITE_WAS_NOT_BLOCKED_OR_SELF_CHECK_FAILED\n"
.Lab_bad_text_end:
larativa_room_a_bwrite_end:
.p2align 4
.globl larativa_room_c_start,larativa_room_c_end
larativa_room_c_start:
 movw %cs,%ax
 cmpw $0x23,%ax
 jne .Lc_bad
 RW .Lc_ok,.Lc_ok_end
 RX
.Lc_bad: RW .Lc_bad_text,.Lc_bad_text_end; RX
.Lc_ok: .ascii "[USER] ROOM_C_COMPLETED\n"
.Lc_ok_end:
.Lc_bad_text: .ascii "[FAIL] ROOM_C_NOT_RING3\n"
.Lc_bad_text_end:
larativa_room_c_end:
