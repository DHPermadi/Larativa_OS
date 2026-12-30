#ifndef LARATIVA_X86_64_APIC_H
#define LARATIVA_X86_64_APIC_H

#include <stdbool.h>
#include <stdint.h>

#define LARATIVA_LAPIC_TIMER_VECTOR 0x40u

void larativa_lapic_set_physical_base_override(uint64_t physical_base);
bool larativa_lapic_init(void);
/* Calibrated monotonic TSC clock used for controller deadlines before scheduler start. */
bool larativa_clock_calibrate(void);
bool larativa_clock_now_us(uint64_t *out_microseconds);
/* Must pass a 15-second monotonic-clock vs calibrated LAPIC cross-check before NVMe is enabled. */
bool larativa_clock_validate_against_lapic(void);
bool larativa_clock_is_validated(void);
/* Called from the periodic APIC timer to accumulate ACPI PM-timer wraparound. */
void larativa_clock_update(void);
bool larativa_clock_is_ready(void);
bool larativa_lapic_timer_start_100hz(void);
void larativa_lapic_eoi(void);
uint64_t larativa_lapic_ticks_per_second(void);
bool larativa_lapic_uses_x2apic(void);

#endif
