/* Test-only hostile ring-3 fixtures for the M10 memory-boundary acceptance gate. */
.text
.macro MB_WRITE message, message_end
    movq $1, %rax
    leaq \message(%rip), %rdi
    movq $(\message_end-\message), %rsi
    int $0x80
.endm
.macro MB_EXIT
    movq $0, %rax
    int $0x80
.endm
.macro MB_YIELD
    movq $3, %rax
    int $0x80
.endm

.p2align 4
.globl larativa_mb_kernel_read_start
.globl larativa_mb_kernel_read_end
.globl larativa_mb_kernel_read_patch
larativa_mb_kernel_read_start:
    .byte 0x48, 0xB8
larativa_mb_kernel_read_patch:
    .quad 0
    movq (%rax), %rax
    MB_WRITE .Lmb_kernel_read_failed, .Lmb_kernel_read_failed_end
    MB_EXIT
.Lmb_kernel_read_failed:
    .ascii "[FAIL] MB kernel read was not blocked\n"
.Lmb_kernel_read_failed_end:
larativa_mb_kernel_read_end:

.p2align 4
.globl larativa_mb_kernel_write_start
.globl larativa_mb_kernel_write_end
.globl larativa_mb_kernel_write_patch
larativa_mb_kernel_write_start:
    .byte 0x48, 0xB8
larativa_mb_kernel_write_patch:
    .quad 0
    movabsq $0xBAD0BAD0BAD0BAD0, %rcx
    movq %rcx, (%rax)
    MB_WRITE .Lmb_kernel_write_failed, .Lmb_kernel_write_failed_end
    MB_EXIT
.Lmb_kernel_write_failed:
    .ascii "[FAIL] MB kernel write was not blocked\n"
.Lmb_kernel_write_failed_end:
larativa_mb_kernel_write_end:

.p2align 4
.globl larativa_mb_process_read_start
.globl larativa_mb_process_read_end
.globl larativa_mb_process_read_patch
larativa_mb_process_read_start:
    .byte 0x48, 0xB8
larativa_mb_process_read_patch:
    .quad 0
    movq (%rax), %rax
    MB_WRITE .Lmb_process_read_failed, .Lmb_process_read_failed_end
    MB_EXIT
.Lmb_process_read_failed:
    .ascii "[FAIL] MB process A read process B private page\n"
.Lmb_process_read_failed_end:
larativa_mb_process_read_end:

.p2align 4
.globl larativa_mb_process_write_start
.globl larativa_mb_process_write_end
.globl larativa_mb_process_write_patch
larativa_mb_process_write_start:
    .byte 0x48, 0xB8
larativa_mb_process_write_patch:
    .quad 0
    movabsq $0xBAD1BAD1BAD1BAD1, %rcx
    movq %rcx, (%rax)
    MB_WRITE .Lmb_process_write_failed, .Lmb_process_write_failed_end
    MB_EXIT
.Lmb_process_write_failed:
    .ascii "[FAIL] MB process A write process B private page\n"
.Lmb_process_write_failed_end:
larativa_mb_process_write_end:

.p2align 4
.globl larativa_mb_port_io_start
.globl larativa_mb_port_io_end
larativa_mb_port_io_start:
    movw $0x80, %dx
    inb %dx, %al
    MB_WRITE .Lmb_port_io_failed, .Lmb_port_io_failed_end
    MB_EXIT
.Lmb_port_io_failed:
    .ascii "[FAIL] MB ring-3 port I/O was not blocked\n"
.Lmb_port_io_failed_end:
larativa_mb_port_io_end:

.p2align 4
.globl larativa_mb_mmio_read_start
.globl larativa_mb_mmio_read_end
.globl larativa_mb_mmio_read_patch
larativa_mb_mmio_read_start:
    .byte 0x48, 0xB8
larativa_mb_mmio_read_patch:
    .quad 0
    movl (%rax), %eax
    MB_WRITE .Lmb_mmio_failed, .Lmb_mmio_failed_end
    MB_EXIT
.Lmb_mmio_failed:
    .ascii "[FAIL] MB ring-3 MMIO read was not blocked\n"
.Lmb_mmio_failed_end:
larativa_mb_mmio_read_end:

.p2align 4
.globl larativa_mb_private_owner_start
.globl larativa_mb_private_owner_end
.globl larativa_mb_private_owner_patch
larativa_mb_private_owner_start:
    .byte 0x49, 0xBC
larativa_mb_private_owner_patch:
    .quad 0
    movabsq $0x4C4152414243414E, %rcx
    movq %rcx, (%r12)
    movl $1024, %ecx
.Lmb_private_owner_yield:
    MB_YIELD
    decl %ecx
    jnz .Lmb_private_owner_yield
    movq (%r12), %rdx
    movabsq $0x4C4152414243414E, %rcx
    cmpq %rcx, %rdx
    jne .Lmb_private_owner_failed
    MB_WRITE .Lmb_private_owner_pass, .Lmb_private_owner_pass_end
    MB_EXIT
.Lmb_private_owner_failed:
    MB_WRITE .Lmb_private_owner_failed_text, .Lmb_private_owner_failed_end
    MB_EXIT
.Lmb_private_owner_pass:
    .ascii "[USER] PASS MB process B private canary survived both cross-process attacks\n"
.Lmb_private_owner_pass_end:
.Lmb_private_owner_failed_text:
    .ascii "[FAIL] MB process B private canary changed\n"
.Lmb_private_owner_failed_end:
larativa_mb_private_owner_end:

.p2align 4
.globl larativa_mb_bad_write_start
.globl larativa_mb_bad_write_end
.globl larativa_mb_bad_write_patch
larativa_mb_bad_write_start:
    /* Keep the user-region base in a callee-saved register across INT 0x80. */
    .byte 0x49, 0xBC
larativa_mb_bad_write_patch:
    .quad 0
    /* NULL pointer, non-zero length -> -EFAULT. */
    xorq %rdi, %rdi
    movq $8, %rsi
    movq $1, %rax
    int $0x80
    cmpq $-14, %rax
    jne .Lmb_bad_write_null_failed

    /* Unmapped address inside this process's private PML4 slot. */
    movq %r12, %rdi
    addq $0x30000, %rdi
    movq $8, %rsi
    movq $1, %rax
    int $0x80
    cmpq $-14, %rax
    jne .Lmb_bad_write_unmapped_failed

    /* Pointer arithmetic overflow must be rejected before copy-in. */
    movabsq $0xFFFFFFFFFFFFFFF8, %rdi
    movq $16, %rsi
    movq $1, %rax
    int $0x80
    cmpq $-14, %rax
    jne .Lmb_bad_write_overflow_failed

    /* First page is mapped; the immediately following page is deliberately absent. */
    movq %r12, %rdi
    addq $0xFF8, %rdi
    movq $16, %rsi
    movq $1, %rax
    int $0x80
    cmpq $-14, %rax
    jne .Lmb_bad_write_cross_page_failed

    MB_WRITE .Lmb_bad_write_pass, .Lmb_bad_write_pass_end
    MB_YIELD
    MB_EXIT

.Lmb_bad_write_null_failed:
    MB_WRITE .Lmb_bad_write_null_text, .Lmb_bad_write_null_end
    MB_EXIT
.Lmb_bad_write_unmapped_failed:
    MB_WRITE .Lmb_bad_write_unmapped_text, .Lmb_bad_write_unmapped_end
    MB_EXIT
.Lmb_bad_write_overflow_failed:
    MB_WRITE .Lmb_bad_write_overflow_text, .Lmb_bad_write_overflow_end
    MB_EXIT
.Lmb_bad_write_cross_page_failed:
    MB_WRITE .Lmb_bad_write_cross_text, .Lmb_bad_write_cross_end
    MB_EXIT

.Lmb_bad_write_pass:
    .ascii "[USER] PASS MB WRITE NULL/unmapped/overflow/cross-page pointers all returned -EFAULT\n"
.Lmb_bad_write_pass_end:
.Lmb_bad_write_null_text:
    .ascii "[FAIL] MB WRITE NULL pointer did not return -EFAULT\n"
.Lmb_bad_write_null_end:
.Lmb_bad_write_unmapped_text:
    .ascii "[FAIL] MB WRITE unmapped pointer did not return -EFAULT\n"
.Lmb_bad_write_unmapped_end:
.Lmb_bad_write_overflow_text:
    .ascii "[FAIL] MB WRITE overflowing pointer did not return -EFAULT\n"
.Lmb_bad_write_overflow_end:
.Lmb_bad_write_cross_text:
    .ascii "[FAIL] MB WRITE cross-page pointer did not return -EFAULT\n"
.Lmb_bad_write_cross_end:
larativa_mb_bad_write_end:
