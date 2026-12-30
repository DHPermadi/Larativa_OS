#ifndef LARATIVA_X86_64_CPU_H
#define LARATIVA_X86_64_CPU_H

#include <stdint.h>

static inline void larativa_cli(void) { __asm__ __volatile__("cli" ::: "memory"); }
static inline void larativa_sti(void) { __asm__ __volatile__("sti" ::: "memory"); }
static inline void larativa_hlt(void) { __asm__ __volatile__("hlt"); }
static inline void larativa_pause(void) { __asm__ __volatile__("pause"); }
static inline void larativa_out8(uint16_t port, uint8_t value) { __asm__ __volatile__("outb %0, %1" :: "a"(value), "Nd"(port)); }
static inline uint8_t larativa_in8(uint16_t port) { uint8_t value; __asm__ __volatile__("inb %1, %0" : "=a"(value) : "Nd"(port)); return value; }
static inline uint32_t larativa_in32(uint16_t port) { uint32_t value; __asm__ __volatile__("inl %1, %0" : "=a"(value) : "Nd"(port)); return value; }
static inline void larativa_io_wait(void) { larativa_out8(0x80, 0); }

static inline uint64_t larativa_read_rflags(void) { uint64_t value; __asm__ __volatile__("pushfq; popq %0" : "=r"(value)); return value; }
static inline uint64_t larativa_irq_save(void) { uint64_t flags = larativa_read_rflags(); larativa_cli(); return flags; }
static inline void larativa_irq_restore(uint64_t flags) { if (flags & (1ULL << 9)) larativa_sti(); }
static inline uint64_t larativa_read_cr0(void) { uint64_t value; __asm__ __volatile__("mov %%cr0, %0" : "=r"(value)); return value; }
static inline void larativa_write_cr0(uint64_t value) { __asm__ __volatile__("mov %0, %%cr0" :: "r"(value) : "memory"); }
static inline uint64_t larativa_read_cr3(void) { uint64_t value; __asm__ __volatile__("mov %%cr3, %0" : "=r"(value)); return value; }
static inline void larativa_write_cr3(uint64_t value) { __asm__ __volatile__("mov %0, %%cr3" :: "r"(value) : "memory"); }
static inline void larativa_invlpg(uint64_t address) { __asm__ __volatile__("invlpg (%0)" :: "r"(address) : "memory"); }
static inline uint64_t larativa_read_cr2(void) { uint64_t value; __asm__ __volatile__("mov %%cr2, %0" : "=r"(value)); return value; }
static inline uint64_t larativa_read_cr4(void) { uint64_t value; __asm__ __volatile__("mov %%cr4, %0" : "=r"(value)); return value; }
static inline void larativa_cpuid(uint32_t leaf, uint32_t subleaf, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d) {
    uint32_t ra, rb, rc, rd;
    __asm__ __volatile__("cpuid" : "=a"(ra), "=b"(rb), "=c"(rc), "=d"(rd) : "a"(leaf), "c"(subleaf));
    if (a) *a = ra; if (b) *b = rb; if (c) *c = rc; if (d) *d = rd;
}
static inline uint64_t larativa_rdmsr(uint32_t msr) { uint32_t low, high; __asm__ __volatile__("rdmsr" : "=a"(low), "=d"(high) : "c"(msr)); return ((uint64_t)high << 32) | low; }
static inline void larativa_wrmsr(uint32_t msr, uint64_t value) { uint32_t low=(uint32_t)value, high=(uint32_t)(value>>32); __asm__ __volatile__("wrmsr" :: "c"(msr), "a"(low), "d"(high) : "memory"); }

#endif
