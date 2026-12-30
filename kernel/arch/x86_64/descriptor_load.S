/* x86-64 descriptor-table loaders. Microsoft x64 ABI: first argument in RCX. */
.text
.p2align 4
.globl larativa_load_gdt
larativa_load_gdt:
    lgdt (%rcx)
    pushq $0x08
    leaq .Llarativa_cs_reloaded(%rip), %rax
    pushq %rax
    lretq
.Llarativa_cs_reloaded:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    retq

.p2align 4
.globl larativa_load_idt
larativa_load_idt:
    lidt (%rcx)
    retq

.p2align 4
.globl larativa_load_tr
larativa_load_tr:
    ltr %cx
    retq

.p2align 4
.globl larativa_reset_fs_gs
larativa_reset_fs_gs:
    xorq %rax, %rax
    movw %ax, %fs
    movw %ax, %gs
    xorl %eax, %eax
    xorl %edx, %edx
    movl $0xC0000100, %ecx /* IA32_FS_BASE */
    wrmsr
    movl $0xC0000101, %ecx /* IA32_GS_BASE */
    wrmsr
    movl $0xC0000102, %ecx /* IA32_KERNEL_GS_BASE */
    wrmsr
    retq
