#ifndef LARATIVA_ACPI_PM_TIMER_CONTRACT_H
#define LARATIVA_ACPI_PM_TIMER_CONTRACT_H

#include <stdbool.h>
#include <stdint.h>

#define LARATIVA_ACPI_PM_TIMER_HZ 3579545ULL

static inline bool larativa_acpi_pm_timer_width_valid(uint8_t width) {
    return width == 24u || width == 32u;
}

static inline uint32_t larativa_acpi_pm_timer_read_le32(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static inline uint64_t larativa_acpi_pm_timer_read_le64(const uint8_t *bytes) {
    return (uint64_t)larativa_acpi_pm_timer_read_le32(bytes) |
           ((uint64_t)larativa_acpi_pm_timer_read_le32(bytes + 4) << 32);
}

/* Decode FADT PM_TMR_BLK and X_PM_TMR_BLK after the enclosing SDT checksum passes. */
static inline bool larativa_acpi_pm_timer_decode_fadt(const uint8_t *fadt,
                                                       uint32_t length,
                                                       uint16_t *out_port,
                                                       uint8_t *out_width) {
    if (!fadt || !out_port || !out_width || length < 92u) return false;
    uint32_t legacy_port = larativa_acpi_pm_timer_read_le32(fadt + 76u);
    uint8_t timer_length = fadt[91u];
    uint32_t flags = length >= 116u ? larativa_acpi_pm_timer_read_le32(fadt + 112u) : 0u;
    uint8_t width = (flags & (1u << 8)) ? 32u : 24u;
    bool found = legacy_port != 0u && timer_length >= 4u && legacy_port <= 0xFFFCu;
    uint16_t port = found ? (uint16_t)legacy_port : 0u;

    if (length >= 220u) {
        const uint8_t *gas = fadt + 208u;
        uint8_t address_space = gas[0];
        uint8_t gas_width = gas[1];
        uint8_t bit_offset = gas[2];
        uint8_t access_size = gas[3];
        uint64_t address = larativa_acpi_pm_timer_read_le64(gas + 4u);
        if (address_space == 1u && gas_width == 32u &&
            bit_offset == 0u && (access_size == 0u || access_size == 3u) &&
            address != 0u && address <= 0xFFFCu) {
            port = (uint16_t)address;
            /* GAS describes the register access width. FADT TMR_VAL_EXT
             * determines whether the running counter is 24 or 32 bits. */
            found = true;
        }
    }
    if (!found) return false;
    *out_port = port;
    *out_width = width;
    return true;
}

static inline uint32_t larativa_acpi_pm_timer_mask(uint8_t width) {
    return width == 32u ? 0xFFFFFFFFu : (width == 24u ? 0x00FFFFFFu : 0u);
}

/* Unsigned subtraction plus the hardware width mask handles one counter wrap. */
static inline uint32_t larativa_acpi_pm_timer_delta(uint32_t previous,
                                                     uint32_t current,
                                                     uint8_t width) {
    uint32_t mask = larativa_acpi_pm_timer_mask(width);
    return mask ? ((current - previous) & mask) : 0u;
}

/* Read the PM timer three times and retain the newest sample from the closest
 * pair. This tolerates one isolated bad read while preserving wrap-aware order. */
#define LARATIVA_ACPI_PM_TIMER_MAX_SAMPLE_DELTA 35795u /* 10 ms at 3.579545 MHz */
static inline bool larativa_acpi_pm_timer_stable_sample(uint32_t first,
                                                         uint32_t second,
                                                         uint32_t third,
                                                         uint8_t width,
                                                         uint32_t *out_sample) {
    if (!out_sample || !larativa_acpi_pm_timer_width_valid(width)) return false;
    uint32_t ab = larativa_acpi_pm_timer_delta(first, second, width);
    uint32_t ba = larativa_acpi_pm_timer_delta(second, first, width);
    uint32_t bc = larativa_acpi_pm_timer_delta(second, third, width);
    uint32_t cb = larativa_acpi_pm_timer_delta(third, second, width);
    uint32_t ca = larativa_acpi_pm_timer_delta(third, first, width);
    uint32_t ac = larativa_acpi_pm_timer_delta(first, third, width);

    uint32_t best_distance = ab < ba ? ab : ba;
    uint32_t best_sample = ab <= ba ? second : first;

    uint32_t distance_bc = bc < cb ? bc : cb;
    if (distance_bc < best_distance) {
        best_distance = distance_bc;
        best_sample = bc <= cb ? third : second;
    }

    uint32_t distance_ca = ca < ac ? ca : ac;
    if (distance_ca < best_distance) {
        best_distance = distance_ca;
        best_sample = ca <= ac ? first : third;
    }

    if (best_distance > LARATIVA_ACPI_PM_TIMER_MAX_SAMPLE_DELTA) return false;
    *out_sample = best_sample & larativa_acpi_pm_timer_mask(width);
    return true;
}

static inline bool larativa_clock_elapsed_matches_lapic(uint64_t elapsed_us,
                                                         uint64_t lapic_ticks,
                                                         uint64_t lapic_ticks_per_second,
                                                         uint32_t tolerance_permille) {
    if (lapic_ticks == 0u || lapic_ticks_per_second == 0u || tolerance_permille > 250u)
        return false;
    if (lapic_ticks > UINT64_MAX / 1000000ULL) return false;
    uint64_t numerator = lapic_ticks * 1000000ULL;
    uint64_t expected_us = numerator / lapic_ticks_per_second;
    if (expected_us == 0u) return false;
    uint64_t difference = elapsed_us >= expected_us ? elapsed_us - expected_us : expected_us - elapsed_us;
    uint64_t allowed = (expected_us / 1000ULL) * tolerance_permille +
                       ((expected_us % 1000ULL) * tolerance_permille) / 1000ULL;
    return difference <= allowed;
}

static inline bool larativa_acpi_pm_timer_ticks_to_us(uint64_t ticks, uint64_t *out_us) {
    if (!out_us) return false;
    uint64_t seconds = ticks / LARATIVA_ACPI_PM_TIMER_HZ;
    uint64_t remainder = ticks % LARATIVA_ACPI_PM_TIMER_HZ;
    if (seconds > UINT64_MAX / 1000000ULL) return false;
    *out_us = seconds * 1000000ULL +
        (remainder * 1000000ULL) / LARATIVA_ACPI_PM_TIMER_HZ;
    return true;
}

#endif
