#include "apic.h"
#include "cpu.h"
#include "../../include/larativa_kernel.h"
#include "../../mm/memory.h"
#include "../../firmware/acpi.h"
#include "../../firmware/acpi_pm_timer_contract.h"
#include "clock_validation_contract.h"

#define IA32_APIC_BASE_MSR       0x1Bu
#define IA32_APIC_BASE_ENABLE    (1ULL << 11)
#define IA32_APIC_BASE_X2_ENABLE (1ULL << 10)
#define IA32_APIC_BASE_ADDRESS   0x0000000FFFFFF000ULL
#define CPUID_FEATURES           1u
#define CPUID_EDX_MSR            (1u << 5)
#define CPUID_EDX_APIC           (1u << 9)
#define CPUID_ECX_X2APIC         (1u << 21)
#define APIC_REG_TPR             0x080u
#define APIC_REG_EOI             0x0B0u
#define APIC_REG_SVR             0x0F0u
#define APIC_REG_LVT_TIMER       0x320u
#define APIC_REG_INITIAL_COUNT  0x380u
#define APIC_REG_CURRENT_COUNT  0x390u
#define APIC_REG_DIVIDE_CONFIG  0x3E0u
#define APIC_SVR_ENABLE          (1u << 8)
#define APIC_LVT_MASKED          (1u << 16)
#define APIC_LVT_PERIODIC        (1u << 17)
#define PIT_CHANNEL2_PORT        0x42u
#define PIT_COMMAND_PORT         0x43u
#define PIT_CONTROL_PORT         0x61u
#define PIT_CHANNEL2_MODE0       0xB0u
#define PIT_10MS_COUNT           11932u
#define TIMER_FALLBACK_COUNT     10000000u
#define APIC_DIVIDE_BY_16        0x3u

static volatile uint32_t *g_lapic_mmio;
static bool g_lapic_ready;
static bool g_x2apic_mode;
static bool g_timer_calibrated;
static uint64_t g_ticks_per_second;
static uint64_t g_madt_lapic_override;
static uint64_t g_tsc_frequency_hz;
static bool g_clock_ready;
typedef enum { CLOCK_SOURCE_NONE = 0, CLOCK_SOURCE_TSC, CLOCK_SOURCE_ACPI_PM_TIMER } clock_source_t;
static clock_source_t g_clock_source;
static uint16_t g_pm_timer_port;
static uint8_t g_pm_timer_width;
static uint32_t g_pm_timer_mask;
static uint32_t g_pm_timer_last;
static uint64_t g_pm_timer_accumulated_ticks;
static bool g_pm_timer_initialized;
static volatile uint64_t g_lapic_observed_ticks;
static bool g_clock_validated;

static uint64_t read_tsc_ordered(void) {
    uint32_t low = 0, high = 0;
    __asm__ __volatile__("lfence; rdtsc; lfence" : "=a"(low), "=d"(high) :: "memory");
    return ((uint64_t)high << 32) | low;
}

static bool calibrate_invariant_tsc(void) {
    uint32_t max_extended = 0, eax = 0, ebx = 0, ecx = 0, edx = 0;
    larativa_cpuid(0x80000000u, 0, &max_extended, NULL, NULL, NULL);
    if (max_extended < 0x80000007u) return false;
    larativa_cpuid(0x80000007u, 0, &eax, &ebx, &ecx, &edx);
    (void)eax; (void)ebx; (void)ecx;
    if (!(edx & (1u << 8))) return false;

    uint8_t old_control = larativa_in8(PIT_CONTROL_PORT);
    larativa_out8(PIT_CONTROL_PORT, (uint8_t)(old_control & (uint8_t)~0x01u));
    larativa_out8(PIT_COMMAND_PORT, PIT_CHANNEL2_MODE0);
    larativa_out8(PIT_CHANNEL2_PORT, (uint8_t)(PIT_10MS_COUNT & 0xFFu));
    larativa_out8(PIT_CHANNEL2_PORT, (uint8_t)((PIT_10MS_COUNT >> 8) & 0xFFu));
    larativa_out8(PIT_CONTROL_PORT, (uint8_t)((old_control & (uint8_t)~0x02u) | 0x01u));

    uint64_t start = read_tsc_ordered();
    bool completed = false;
    for (uint32_t spin = 0; spin < 20000000u; ++spin) {
        if (larativa_in8(PIT_CONTROL_PORT) & 0x20u) { completed = true; break; }
        larativa_pause();
    }
    uint64_t end = read_tsc_ordered();
    larativa_out8(PIT_CONTROL_PORT, old_control);
    if (!completed || end <= start) return false;

    uint64_t delta = end - start;
    if (delta > UINT64_MAX / 1193182ULL) return false;
    uint64_t frequency = (delta * 1193182ULL) / (uint64_t)PIT_10MS_COUNT;
    if (frequency < 1000000ULL || frequency > 10000000000ULL) return false;

    g_tsc_frequency_hz = frequency;
    g_clock_source = CLOCK_SOURCE_TSC;
    g_clock_ready = true;
    larativa_serial_write("[CLOCK] Invariant TSC calibrated against PIT channel 2; Hz=");
    larativa_serial_write_u64(g_tsc_frequency_hz);
    larativa_serial_write(".\n");
    return true;
}

static bool read_pm_timer_stable(uint32_t *out_value) {
    if (!out_value || g_pm_timer_port == 0u ||
        !larativa_acpi_pm_timer_width_valid(g_pm_timer_width)) return false;
    uint32_t first = larativa_in32(g_pm_timer_port);
    uint32_t second = larativa_in32(g_pm_timer_port);
    uint32_t third = larativa_in32(g_pm_timer_port);
    return larativa_acpi_pm_timer_stable_sample(first, second, third,
                                                 g_pm_timer_width, out_value);
}

static bool configure_acpi_pm_timer(void) {
    const larativa_acpi_info_t *acpi = larativa_acpi_get_info();
    if (!acpi || !acpi->has_pm_timer || acpi->pm_timer_port == 0u ||
        !larativa_acpi_pm_timer_width_valid(acpi->pm_timer_width)) return false;

    g_pm_timer_port = acpi->pm_timer_port;
    g_pm_timer_width = acpi->pm_timer_width;
    g_pm_timer_mask = larativa_acpi_pm_timer_mask(g_pm_timer_width);
    if (!read_pm_timer_stable(&g_pm_timer_last)) {
        g_pm_timer_initialized = false;
        return false;
    }
    g_pm_timer_last &= g_pm_timer_mask;
    g_pm_timer_accumulated_ticks = 0;
    g_pm_timer_initialized = true;
    g_clock_source = CLOCK_SOURCE_ACPI_PM_TIMER;
    g_clock_ready = true;

    larativa_serial_write("[CLOCK] Invariant TSC unavailable or unusable; using ACPI PM timer port ");
    larativa_serial_write_hex64(g_pm_timer_port);
    larativa_serial_write(" width=");
    larativa_serial_write_u64(g_pm_timer_width);
    larativa_serial_write(" bits at 3579545 Hz.\n");
    return true;
}

bool larativa_clock_calibrate(void) {
    g_clock_ready = false;
    g_clock_validated = false;
    g_lapic_observed_ticks = 0;
    g_clock_source = CLOCK_SOURCE_NONE;
    g_pm_timer_initialized = false;
    g_tsc_frequency_hz = 0;
    if (calibrate_invariant_tsc()) return true;
    if (configure_acpi_pm_timer()) return true;
    larativa_serial_write("[CLOCK] No usable invariant TSC or ACPI System-I/O PM timer; monotonic deadlines unavailable.\n");
    return false;
}

static bool pm_timer_update_locked(void) {
    if (!g_pm_timer_initialized || g_pm_timer_port == 0u || g_pm_timer_mask == 0u) return false;
    uint32_t current = 0;
    if (!read_pm_timer_stable(&current)) return false;
    current &= g_pm_timer_mask;
    uint32_t delta = larativa_acpi_pm_timer_delta(g_pm_timer_last, current, g_pm_timer_width);
    if (UINT64_MAX - g_pm_timer_accumulated_ticks < delta) return false;
    g_pm_timer_accumulated_ticks += delta;
    g_pm_timer_last = current;
    return true;
}

bool larativa_clock_now_us(uint64_t *out_microseconds) {
    if (!out_microseconds || !g_clock_ready) return false;
    if (g_clock_source == CLOCK_SOURCE_TSC) {
        if (g_tsc_frequency_hz == 0u) return false;
        uint64_t ticks = read_tsc_ordered();
        uint64_t seconds = ticks / g_tsc_frequency_hz;
        uint64_t remainder = ticks % g_tsc_frequency_hz;
        if (seconds > UINT64_MAX / 1000000ULL) return false;
        *out_microseconds = seconds * 1000000ULL +
            (remainder * 1000000ULL) / g_tsc_frequency_hz;
        return true;
    }
    if (g_clock_source == CLOCK_SOURCE_ACPI_PM_TIMER) {
        uint64_t flags = larativa_irq_save();
        bool updated = pm_timer_update_locked();
        uint64_t ticks = g_pm_timer_accumulated_ticks;
        larativa_irq_restore(flags);
        return updated && larativa_acpi_pm_timer_ticks_to_us(ticks, out_microseconds);
    }
    return false;
}

void larativa_clock_update(void) {
    ++g_lapic_observed_ticks;
    if (g_clock_source != CLOCK_SOURCE_ACPI_PM_TIMER) return;
    uint64_t flags = larativa_irq_save();
    (void)pm_timer_update_locked();
    larativa_irq_restore(flags);
}


bool larativa_clock_is_ready(void) { return g_clock_ready; }
bool larativa_clock_is_validated(void) { return g_clock_validated; }

void larativa_lapic_set_physical_base_override(uint64_t physical_base) {
    g_madt_lapic_override = physical_base & IA32_APIC_BASE_ADDRESS;
}

static uint32_t lapic_read(uint32_t offset) {
    if (g_x2apic_mode) {
        return (uint32_t)larativa_rdmsr(0x800u + (offset >> 4));
    }
    return g_lapic_mmio[offset / sizeof(uint32_t)];
}

static void lapic_write(uint32_t offset, uint32_t value) {
    if (g_x2apic_mode) {
        larativa_wrmsr(0x800u + (offset >> 4), value);
    } else {
        g_lapic_mmio[offset / sizeof(uint32_t)] = value;
        (void)g_lapic_mmio[0x020u / sizeof(uint32_t)];
    }
}

/* The compiler must not optimize away MMIO ordering around APIC register writes. */
static void lapic_mmio_fence(void) {
    __asm__ __volatile__("mfence" ::: "memory");
}

static bool map_lapic_mmio(uint64_t physical_base) {
    uint64_t physical_page = physical_base & ~(LARATIVA_PAGE_SIZE - 1ULL);
    uint64_t mapped_physical = 0;
    uint32_t flags = LARATIVA_VM_WRITE | LARATIVA_VM_PWT | LARATIVA_VM_PCD;
    if (larativa_vmm_translate(physical_page, &mapped_physical, NULL)) {
        if ((mapped_physical & ~(LARATIVA_PAGE_SIZE - 1ULL)) != physical_page) {
            larativa_serial_write("[APIC] Identity VA for local APIC maps to a different physical page.\n");
            return false;
        }
        if (!larativa_vmm_protect_page(physical_page, flags)) {
            larativa_serial_write("[APIC] Could not mark local APIC page uncached.\n");
            return false;
        }
    } else if (!larativa_vmm_map_page(physical_page, physical_page, flags)) {
        larativa_serial_write("[APIC] Could not create uncached local APIC mapping.\n");
        return false;
    }
    g_lapic_mmio = (volatile uint32_t *)(uintptr_t)physical_page;
    return true;
}

bool larativa_lapic_init(void) {
    uint32_t a = 0, b = 0, c = 0, d = 0;
    larativa_cpuid(0, 0, &a, &b, &c, &d);
    if (a < CPUID_FEATURES) {
        larativa_serial_write("[APIC] CPUID feature leaf unavailable.\n");
        return false;
    }
    larativa_cpuid(CPUID_FEATURES, 0, &a, &b, &c, &d);
    if (!(d & CPUID_EDX_MSR) || !(d & CPUID_EDX_APIC)) {
        larativa_serial_write("[APIC] CPU does not advertise MSR + local APIC support.\n");
        return false;
    }

    uint64_t apic_base = larativa_rdmsr(IA32_APIC_BASE_MSR);
    g_x2apic_mode = (apic_base & IA32_APIC_BASE_X2_ENABLE) != 0;
    if (!g_x2apic_mode && g_madt_lapic_override != 0) {
        apic_base = (apic_base & ~IA32_APIC_BASE_ADDRESS) | g_madt_lapic_override;
    }
    if (g_x2apic_mode && !(c & CPUID_ECX_X2APIC)) {
        larativa_serial_write("[APIC] Firmware selected x2APIC but CPUID does not advertise it.\n");
        return false;
    }
    apic_base |= IA32_APIC_BASE_ENABLE;
    larativa_wrmsr(IA32_APIC_BASE_MSR, apic_base);

    if (!g_x2apic_mode) {
        uint64_t physical = apic_base & IA32_APIC_BASE_ADDRESS;
        if (physical == 0 || !map_lapic_mmio(physical)) return false;
    }

    g_lapic_ready = true;
    lapic_write(APIC_REG_TPR, 0);
    lapic_write(APIC_REG_LVT_TIMER, APIC_LVT_MASKED | LARATIVA_LAPIC_TIMER_VECTOR);
    lapic_write(APIC_REG_SVR, APIC_SVR_ENABLE | 0xFFu);
    lapic_mmio_fence();

    larativa_serial_write("[APIC] Local APIC enabled; mode: ");
    larativa_serial_write(g_x2apic_mode ? "x2APIC MSR interface\n" : "xAPIC uncached MMIO\n");
    larativa_serial_write("[APIC] Timer vector: 0x40; spurious vector: 0xFF.\n");
    return true;
}

static uint32_t calibrate_timer_10ms(void) {
    /* Calibrate the local APIC down-counter against PIT channel 2 for ~10 ms. */
    uint8_t old_control = larativa_in8(PIT_CONTROL_PORT);
    uint32_t measured = 0;
    lapic_write(APIC_REG_LVT_TIMER, APIC_LVT_MASKED | LARATIVA_LAPIC_TIMER_VECTOR);
    lapic_write(APIC_REG_DIVIDE_CONFIG, APIC_DIVIDE_BY_16);
    lapic_write(APIC_REG_INITIAL_COUNT, 0xFFFFFFFFu);

    larativa_out8(PIT_CONTROL_PORT, (uint8_t)(old_control & (uint8_t)~0x01u));
    larativa_out8(PIT_COMMAND_PORT, PIT_CHANNEL2_MODE0);
    larativa_out8(PIT_CHANNEL2_PORT, (uint8_t)(PIT_10MS_COUNT & 0xFFu));
    larativa_out8(PIT_CHANNEL2_PORT, (uint8_t)((PIT_10MS_COUNT >> 8) & 0xFFu));
    larativa_out8(PIT_CONTROL_PORT, (uint8_t)((old_control & (uint8_t)~0x02u) | 0x01u));

    bool completed = false;
    for (uint32_t spin = 0; spin < 20000000u; ++spin) {
        if (larativa_in8(PIT_CONTROL_PORT) & 0x20u) {
            completed = true;
            break;
        }
        larativa_pause();
    }

    uint32_t current = lapic_read(APIC_REG_CURRENT_COUNT);
    if (completed && current < 0xFFFFFFFFu) {
        uint32_t elapsed = 0xFFFFFFFFu - current;
        if (elapsed >= 1000u && elapsed <= 0x19999999u) measured = elapsed;
    }

    /* Restore the firmware's speaker/gate control state. */
    larativa_out8(PIT_CONTROL_PORT, old_control);
    lapic_write(APIC_REG_LVT_TIMER, APIC_LVT_MASKED | LARATIVA_LAPIC_TIMER_VECTOR);
    lapic_write(APIC_REG_INITIAL_COUNT, 0);
    return measured;
}

bool larativa_lapic_timer_start_100hz(void) {
    if (!g_lapic_ready) return false;
    lapic_write(APIC_REG_LVT_TIMER, APIC_LVT_MASKED | LARATIVA_LAPIC_TIMER_VECTOR);
    lapic_write(APIC_REG_DIVIDE_CONFIG, APIC_DIVIDE_BY_16);

    uint32_t count_10ms = calibrate_timer_10ms();
    uint64_t periodic_count;
    if (count_10ms != 0) {
        /* One measured 10 ms count is exactly one 100 Hz timer period. */
        periodic_count = count_10ms;
        g_timer_calibrated = true;
        g_ticks_per_second = 100;
    } else {
        periodic_count = TIMER_FALLBACK_COUNT;
        g_timer_calibrated = false;
        g_ticks_per_second = 0;
    }

    /* Program mode/vector first; writing INITIAL_COUNT starts the counter. */
    lapic_write(APIC_REG_LVT_TIMER,
                LARATIVA_LAPIC_TIMER_VECTOR | APIC_LVT_PERIODIC);
    lapic_write(APIC_REG_INITIAL_COUNT, (uint32_t)periodic_count);
    lapic_mmio_fence();

    larativa_serial_write("[APIC] Local APIC timer started in periodic mode.\n");
    if (g_timer_calibrated) {
        larativa_serial_write("[APIC] PIT channel-2 calibration passed; target: ~100 Hz.\n");
    } else {
        larativa_serial_write("[APIC] PIT calibration unavailable; using uncalibrated fallback count.\n");
    }
    return true;
}

void larativa_lapic_eoi(void) {
    if (!g_lapic_ready) return;
    lapic_write(APIC_REG_EOI, 0);
    lapic_mmio_fence();
}

uint64_t larativa_lapic_ticks_per_second(void) { return g_ticks_per_second; }

static void clock_validation_stop_lapic_timer(void) {
    lapic_write(APIC_REG_LVT_TIMER, LARATIVA_LAPIC_TIMER_VECTOR | APIC_LVT_MASKED);
    lapic_write(APIC_REG_INITIAL_COUNT, 0u);
    lapic_mmio_fence();
}

static void clock_validation_log_attempt(uint32_t attempt,
                                         uint64_t elapsed_us,
                                         uint64_t elapsed_ticks,
                                         uint64_t spins,
                                         const char *result,
                                         const char *reason) {
    larativa_serial_write("[CLOCK-CHECK] attempt=");
    larativa_serial_write_u64(attempt);
    larativa_serial_write("/");
    larativa_serial_write_u64(LARATIVA_CLOCK_VALIDATION_MAX_ATTEMPTS);
    larativa_serial_write(" source=");
    if (g_clock_source == CLOCK_SOURCE_TSC) larativa_serial_write("invariant-tsc");
    else if (g_clock_source == CLOCK_SOURCE_ACPI_PM_TIMER) larativa_serial_write("acpi-pm-timer");
    else larativa_serial_write("none");
    larativa_serial_write(" elapsed_us="); larativa_serial_write_u64(elapsed_us);
    larativa_serial_write(" lapic_ticks="); larativa_serial_write_u64(elapsed_ticks);
    larativa_serial_write(" expected_us=");
    larativa_serial_write_u64(larativa_clock_validation_expected_us(elapsed_ticks, g_ticks_per_second));
    larativa_serial_write(" spins="); larativa_serial_write_u64(spins);
    larativa_serial_write(" result="); larativa_serial_write(result);
    larativa_serial_write("\n");
    if (reason) {
        larativa_serial_write("[CLOCK-CHECK] attempt=");
        larativa_serial_write_u64(attempt);
        larativa_serial_write(" reason=");
        larativa_serial_write(reason);
        larativa_serial_write(".\n");
    }
}

bool larativa_clock_validate_against_lapic(void) {
    const uint64_t required_ticks = LARATIVA_CLOCK_VALIDATION_REQUIRED_TICKS;
    const uint32_t tolerance_permille = 50u; /* +/- 5 percent. */
    uint32_t attempt;
    g_clock_validated = false;

    larativa_serial_write("[CLOCK-CHECK] Comparing monotonic source with calibrated LAPIC (");
    larativa_serial_write(LARATIVA_CLOCK_VALIDATION_LABEL);
    larativa_serial_write("); maximum attempts=");
    larativa_serial_write_u64(LARATIVA_CLOCK_VALIDATION_MAX_ATTEMPTS);
    larativa_serial_write(".\n");

    for (attempt = 1u; attempt <= LARATIVA_CLOCK_VALIDATION_MAX_ATTEMPTS; ++attempt) {
        bool timer_started = g_clock_ready && larativa_lapic_timer_start_100hz();
        bool reached_tick_target = false;
        bool sampled = false;
        bool attempt_matched = false;
        uint64_t start_us = 0u;
        uint64_t end_us = 0u;
        uint64_t start_ticks = 0u;
        uint64_t elapsed_ticks = 0u;
        uint64_t elapsed_us = 0u;
        uint64_t observed_us = 0u;
        uint64_t spins = 0u;
        const char *failure = NULL;

        if (!timer_started || !g_timer_calibrated || g_ticks_per_second != 100u) {
            failure = "calibrated 100 Hz LAPIC timer unavailable";
            if (timer_started) clock_validation_stop_lapic_timer();
        } else if (!larativa_clock_now_us(&start_us)) {
            failure = "monotonic source could not be sampled at attempt start";
            clock_validation_stop_lapic_timer();
        } else {
            start_ticks = g_lapic_observed_ticks;
            observed_us = start_us;

            /* Do not HLT here: if the LAPIC interrupt route is broken, HLT could
             * sleep forever. STI permits timer interrupts while PAUSE keeps the
             * independent spin watchdog executing. */
            larativa_sti();
            for (spins = 0u; spins < LARATIVA_CLOCK_VALIDATION_MAX_SPINS; ++spins) {
                elapsed_ticks = (uint64_t)(g_lapic_observed_ticks - start_ticks);
                if (elapsed_ticks >= required_ticks) {
                    reached_tick_target = true;
                    break;
                }
                if ((spins & LARATIVA_CLOCK_VALIDATION_POLL_MASK) == 0u) {
                    if (!larativa_clock_now_us(&observed_us) || observed_us < start_us) {
                        failure = "monotonic source stopped or became unreadable";
                        break;
                    }
                    if ((observed_us - start_us) > LARATIVA_CLOCK_VALIDATION_MAX_ELAPSED_US) {
                        failure = "LAPIC tick deadline expired";
                        break;
                    }
                }
                larativa_pause();
            }
            larativa_cli();
            clock_validation_stop_lapic_timer();

            elapsed_ticks = (uint64_t)(g_lapic_observed_ticks - start_ticks);
            sampled = larativa_clock_now_us(&end_us) && end_us >= start_us;
            elapsed_us = sampled ? end_us - start_us : 0u;
            attempt_matched = reached_tick_target && sampled &&
                larativa_clock_elapsed_matches_lapic(elapsed_us, elapsed_ticks,
                                                      g_ticks_per_second, tolerance_permille);

            if (!reached_tick_target && !failure)
                failure = "bounded iteration watchdog expired before required LAPIC ticks";
            if (!sampled && !failure)
                failure = "final monotonic sample failed";
            if (reached_tick_target && sampled && !attempt_matched && !failure)
                failure = "elapsed clock disagrees with LAPIC ticks";
        }

        larativa_clock_attempt_action_t action =
            larativa_clock_validation_next_action(attempt, attempt_matched);
        const char *result = action == LARATIVA_CLOCK_ATTEMPT_ACCEPT ? "PASS" :
                             action == LARATIVA_CLOCK_ATTEMPT_RETRY ? "RETRY" : "FAIL";
        clock_validation_log_attempt(attempt, elapsed_us, elapsed_ticks, spins,
                                     result, failure);
        if (action == LARATIVA_CLOCK_ATTEMPT_ACCEPT) {
            g_clock_validated = true;
            larativa_serial_write("[PASS] Clock accuracy gate: monotonic source agrees with calibrated LAPIC within 5 percent.\n");
            return true;
        }
        if (action == LARATIVA_CLOCK_ATTEMPT_RETRY) {
            larativa_serial_write("[CLOCK-CHECK] Retrying independent measurement window.\n");
            continue;
        }
    }

    g_clock_ready = false;
    g_clock_validated = false;
    larativa_serial_write("[FAIL] Clock accuracy gate failed after all three attempts; NVMe disabled.\n");
    return false;
}

bool larativa_lapic_uses_x2apic(void) { return g_x2apic_mode; }
