#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../kernel/firmware/acpi_pm_timer_contract.h"

int main(void) {
    assert(larativa_acpi_pm_timer_width_valid(24));
    assert(larativa_acpi_pm_timer_width_valid(32));
    assert(!larativa_acpi_pm_timer_width_valid(16));
    assert(larativa_acpi_pm_timer_mask(24) == 0x00FFFFFFu);
    assert(larativa_acpi_pm_timer_mask(32) == 0xFFFFFFFFu);
    assert(larativa_acpi_pm_timer_delta(0x00FFFFF0u, 0x00000010u, 24) == 32u);
    assert(larativa_acpi_pm_timer_delta(0xFFFFFFF0u, 0x00000010u, 32) == 32u);
    assert(larativa_acpi_pm_timer_delta(100u, 150u, 24) == 50u);
    uint32_t stable = 0;
    assert(larativa_acpi_pm_timer_stable_sample(100u, 101u, 102u, 24u, &stable));
    assert(stable == 101u);
    assert(larativa_acpi_pm_timer_stable_sample(0x00FFFFFEu, 1u, 3u, 24u, &stable));
    assert(stable == 3u);
    assert(larativa_acpi_pm_timer_stable_sample(100u, 0x00700000u, 102u, 24u, &stable));
    assert(stable == 102u); /* One isolated outlier is discarded. */
    assert(!larativa_acpi_pm_timer_stable_sample(100u, 100000u, 200000u, 24u, &stable));
    assert(larativa_clock_elapsed_matches_lapic(15000000ULL, 1500u, 100u, 50u));
    assert(larativa_clock_elapsed_matches_lapic(14700000ULL, 1500u, 100u, 50u));
    assert(!larativa_clock_elapsed_matches_lapic(13197000000ULL, 1500u, 100u, 50u));
    assert(!larativa_clock_elapsed_matches_lapic(15000000ULL, 0u, 100u, 50u));
    uint64_t us = 0;
    assert(larativa_acpi_pm_timer_ticks_to_us(3579545ULL, &us));
    assert(us == 1000000ULL);
    assert(!larativa_acpi_pm_timer_ticks_to_us(1u, NULL));

    /* Synthetic ACPI FADT: legacy PM_TMR_BLK + extended X_PM_TMR_BLK GAS. */
    uint8_t fadt[220];
    memset(fadt, 0, sizeof(fadt));
    fadt[76] = 0x08; fadt[77] = 0x06; /* 0x608 */
    fadt[91] = 4;
    uint16_t port = 0; uint8_t width = 0;
    assert(larativa_acpi_pm_timer_decode_fadt(fadt, 116, &port, &width));
    assert(port == 0x608u && width == 24u);
    fadt[112] = 0x00; fadt[113] = 0x01; /* TMR_VAL_EXT bit 8 */
    assert(larativa_acpi_pm_timer_decode_fadt(fadt, 116, &port, &width));
    assert(port == 0x608u && width == 32u);
    fadt[208] = 1; fadt[209] = 32; /* GAS register access width is always 32 bits. */
    fadt[212] = 0x10; fadt[213] = 0x06; /* 0x610 */
    fadt[112] = 0; fadt[113] = 0; /* TMR_VAL_EXT clear => 24-bit counter. */
    assert(larativa_acpi_pm_timer_decode_fadt(fadt, 220, &port, &width));
    assert(port == 0x610u && width == 24u);
    fadt[112] = 0x00; fadt[113] = 0x01; /* TMR_VAL_EXT set => 32-bit counter. */
    assert(larativa_acpi_pm_timer_decode_fadt(fadt, 220, &port, &width));
    assert(port == 0x610u && width == 32u);
    fadt[112] = 0; fadt[113] = 0;
    fadt[209] = 24; /* A 24-bit GAS width is invalid for the 32-bit PM_TMR access. */
    assert(larativa_acpi_pm_timer_decode_fadt(fadt, 220, &port, &width));
    assert(port == 0x608u && width == 24u); /* Fall back to valid legacy block. */
    fadt[209] = 32;
    fadt[208] = 0; /* Memory GAS is not supported; retain valid legacy port. */
    assert(larativa_acpi_pm_timer_decode_fadt(fadt, 220, &port, &width));
    assert(port == 0x608u && width == 24u);
    fadt[208] = 1; fadt[209] = 24; fadt[212] = 0x10; fadt[213] = 0x06;
    fadt[210] = 1; /* Non-zero bit offset is invalid; retain legacy block. */
    assert(larativa_acpi_pm_timer_decode_fadt(fadt, 220, &port, &width));
    assert(port == 0x608u && width == 24u);
    fadt[210] = 0; fadt[211] = 2; /* Word access is too narrow for PM timer. */
    assert(larativa_acpi_pm_timer_decode_fadt(fadt, 220, &port, &width));
    assert(port == 0x608u && width == 24u);
    fadt[91] = 3;
    assert(!larativa_acpi_pm_timer_decode_fadt(fadt, 116, &port, &width));
    fadt[76] = 0xFF; fadt[77] = 0xFF; fadt[78] = 0x00; fadt[79] = 0x00;
    assert(!larativa_acpi_pm_timer_decode_fadt(fadt, 116, &port, &width));
    assert(!larativa_acpi_pm_timer_decode_fadt(fadt, 91, &port, &width));
    puts("PASS: ACPI PM timer arithmetic and synthetic FADT decode tests");
    return 0;
}
