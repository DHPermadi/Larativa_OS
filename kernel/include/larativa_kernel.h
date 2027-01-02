#ifndef LARATIVA_KERNEL_H
#define LARATIVA_KERNEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__clang__) || defined(__GNUC__)
#  define LARATIVA_NORETURN __attribute__((noreturn))
#  define LARATIVA_PACKED __attribute__((packed))
#  define LARATIVA_ALIGNED(x) __attribute__((aligned(x)))
#  define LARATIVA_MS_ABI __attribute__((ms_abi))
#else
#  define LARATIVA_NORETURN
#  define LARATIVA_PACKED
#  define LARATIVA_ALIGNED(x)
#  define LARATIVA_MS_ABI
#endif

typedef struct {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rbp;
    uint64_t rbx;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rax;
    uint64_t vector;
    uint64_t error_code;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} larativa_interrupt_frame_t;

/* Keep every field pinned to the exact push order in interrupt_stubs.S. */
_Static_assert(offsetof(larativa_interrupt_frame_t, r15) == 0, "ISR r15 offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, r14) == 8, "ISR r14 offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, r13) == 16, "ISR r13 offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, r12) == 24, "ISR r12 offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, r11) == 32, "ISR r11 offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, r10) == 40, "ISR r10 offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, r9) == 48, "ISR r9 offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, r8) == 56, "ISR r8 offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, rdi) == 64, "ISR rdi offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, rsi) == 72, "ISR rsi offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, rbp) == 80, "ISR rbp offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, rbx) == 88, "ISR rbx offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, rdx) == 96, "ISR rdx offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, rcx) == 104, "ISR rcx offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, rax) == 112, "ISR rax offset mismatch");
_Static_assert(offsetof(larativa_interrupt_frame_t, vector) == 120, "ISR vector offset must match assembly");
_Static_assert(offsetof(larativa_interrupt_frame_t, error_code) == 128, "ISR error-code offset must match assembly");
_Static_assert(offsetof(larativa_interrupt_frame_t, rip) == 136, "ISR RIP offset must match CPU frame");
_Static_assert(offsetof(larativa_interrupt_frame_t, cs) == 144, "ISR CS offset must match CPU frame");
_Static_assert(offsetof(larativa_interrupt_frame_t, rflags) == 152, "ISR RFLAGS offset must match long-mode CPU frame");
_Static_assert(offsetof(larativa_interrupt_frame_t, rsp) == 160, "ISR RSP offset must match long-mode CPU frame");
_Static_assert(offsetof(larativa_interrupt_frame_t, ss) == 168, "ISR SS offset must match long-mode CPU frame");
_Static_assert(sizeof(larativa_interrupt_frame_t) == 176, "long-mode ISR frame must include RSP and SS");

void larativa_kernel_main(void *memory_map,
                          uint64_t map_size,
                          uint64_t descriptor_size,
                          uint32_t descriptor_version,
                          void *image_base,
                          uint64_t image_size,
                          void *acpi_rsdp,
    uint64_t framebuffer_base,
    uint64_t framebuffer_size,
    uint32_t framebuffer_width,
    uint32_t framebuffer_height,
    uint32_t pixels_per_scanline,
    uint32_t pixel_format) LARATIVA_NORETURN;

void larativa_gdt_init(void);
void larativa_gdt_set_rsp0(uint64_t stack_top);
bool larativa_gdt_configure_exception_ists(uint64_t double_fault_top, uint64_t page_fault_top);
uint64_t larativa_gdt_ist_value(uint32_t index);
void larativa_idt_init(void);
bool larativa_idt_enable_exception_ists(void);
uint8_t larativa_idt_ist_index(uint8_t vector);
void larativa_pic_init_masked(void);
void larativa_serial_init(void);
void larativa_serial_write(const char *text);
void larativa_serial_write_hex64(uint64_t value);
void larativa_serial_write_u64(uint64_t value);

larativa_interrupt_frame_t *larativa_interrupt_dispatch(larativa_interrupt_frame_t *frame,
                                                         uint64_t handler_rsp) LARATIVA_MS_ABI;

LARATIVA_NORETURN void larativa_cpu_halt(void);

#endif
